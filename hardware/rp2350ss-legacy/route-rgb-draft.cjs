// 0115 partial reliability routing; preserve legal earlier copper. Node.js.
// 優先度実験では旧配線を保持せず、分類の不整合を探索開始前に拒否する。
// 同一ネット・層・幅・中心線の完全重複のみ削除する。部分重複は変更しない。
function normalizeTracks(tracks){
	const seen=new Set();
	return tracks.filter(t=>{
		const k=JSON.stringify([t.net,t.layer,t.width,[t.a,t.b].sort((a,b)=>a[0]-b[0]||a[1]-b[1])]);
		if(seen.has(k))return false;seen.add(k);return true;
	});
}
function priorityOrder(M,plan){
	if(plan.schemaVersion!==1||!Array.isArray(plan.groups))throw Error("invalid routing priority schema");
	const actual=new Set(M.components.flatMap(c=>c.pads.map(p=>p.net)).filter(n=>n!=="NC")),seen=new Set(),ids=new Set();
	let last=-1;
	for(const g of plan.groups){
		if(ids.has(g.id)||!Number.isInteger(g.priority)||g.priority<last||g.priority<0||g.priority>5||!Array.isArray(g.nets)||!g.nets.length)throw Error("invalid group "+g.id);
		ids.add(g.id);last=g.priority;
		for(const n of g.nets){if(!actual.has(n)||seen.has(n))throw Error("unknown or duplicate net "+n);seen.add(n)}
	}
	for(const n of actual)if(!seen.has(n))throw Error("unclassified net "+n);
	if(plan.groups[0]?.id!=="ground"||plan.groups[0].nets.join()!=="GND")throw Error("ground group required");
	return plan.groups.flatMap(g=>g.nets).filter(n=>n!=="GND");
}
function routeModel(M,prior=null,mode=0,plan=null,strict=true,options={}){
	const repair=options.repairNets?new Set(options.repairNets):null;
	if(repair&&(!prior||plan||repair.has("GND")))throw Error("repair requires baseline and non-GND targets");
	const plannedOrder=plan?priorityOrder(M,plan):null;
	if(plan&&prior)throw Error("priority trial must start without seed");
	// 既存配線を固定した局所比較だけで、既定より厳しい探索離隔を選べる。
	const clear=options.searchClearance??.1;
	if(!Number.isFinite(clear)||clear<.1||clear>.5||(options.searchClearance!==undefined&&!repair))throw Error("invalid fixed-copper search clearance");
	const G=.1,W=M.width,L=M.length,CUT=M.cut,X=Math.round(W/G)+1,Y=Math.round(L/G)+1,N=X*Y, Z=3,vr=.225;
	const layers=["F.Cu","In2.Cu","B.Cu"],round=x=>Math.round(x*1e6)/1e6,dist=(a,b)=>Math.hypot(a[0]-b[0],a[1]-b[1]);
	const tr=(x,y,a)=>{const t=-a*Math.PI/180;return [x*Math.cos(t)-y*Math.sin(t),x*Math.sin(t)+y*Math.cos(t)]};
	const world=(f,x,y)=>{const p=tr(x,y,f.a);return [round(f.x+p[0]),round(f.y+p[1])]};
	const objects=[],pads=[],tracks=[],vias=[],escape=new Map(),stitch=new Set(),keepouts=[],topKeepouts=[],preConnected=[],localResults=[],seeded=new Set(),seedResults=[];
	const portKeepouts=[],crystalKeepouts=[],phaseLog=[],powerLinks=[],reservedPairs=[],earlyGroundLinks=[];let localPhase=true;
	const cross=(a,b,c)=>(b[0]-a[0])*(c[1]-a[1])-(b[1]-a[1])*(c[0]-a[0]);
	function ptseg(p,a,b){const dx=b[0]-a[0],dy=b[1]-a[1],t=Math.max(0,Math.min(1,((p[0]-a[0])*dx+(p[1]-a[1])*dy)/(dx*dx+dy*dy||1)));return Math.hypot(p[0]-a[0]-t*dx,p[1]-a[1]-t*dy)}
	function segdist(a,b,c,d){if(Math.max(a[0],b[0])+1e-9>=Math.min(c[0],d[0])&&Math.max(c[0],d[0])+1e-9>=Math.min(a[0],b[0])&&Math.max(a[1],b[1])+1e-9>=Math.min(c[1],d[1])&&Math.max(c[1],d[1])+1e-9>=Math.min(a[1],b[1])&&cross(a,b,c)*cross(a,b,d)<=0&&cross(c,d,a)*cross(c,d,b)<=0)return 0;return Math.min(ptseg(a,c,d),ptseg(b,c,d),ptseg(c,a,b),ptseg(d,a,b))}
	function inside(p,poly){let pos=false,neg=false;for(let i=0;i<poly.length;i++){const c=cross(poly[i],poly[(i+1)%poly.length],p);if(c>1e-9)pos=true;if(c< -1e-9)neg=true}return !(pos&&neg)}
	function ppoly(p,poly){if(inside(p,poly))return 0;let d=Infinity;for(let i=0;i<poly.length;i++)d=Math.min(d,ptseg(p,poly[i],poly[(i+1)%poly.length]));return d}
	function baseDist(a,b){
		if(!a.poly&&!b.poly)return segdist(a.a,a.b,b.a,b.b);
		if(a.poly&&b.poly){if(inside(a.poly[0],b.poly)||inside(b.poly[0],a.poly))return 0;let d=Infinity;for(let i=0;i<4;i++)for(let j=0;j<4;j++)d=Math.min(d,segdist(a.poly[i],a.poly[(i+1)%4],b.poly[j],b.poly[(j+1)%4]));return d}
		if(a.poly)[a,b]=[b,a];if(inside(a.a,b.poly)||inside(a.b,b.poly))return 0;let d=Infinity;for(let i=0;i<4;i++)d=Math.min(d,segdist(a.a,a.b,b.poly[i],b.poly[(i+1)%4]));return d
	}
	function geom(o){let p=o.poly||[o.a,o.b],r=o.r||0;o.bb=[Math.min(...p.map(q=>q[0]))-r,Math.min(...p.map(q=>q[1]))-r,Math.max(...p.map(q=>q[0]))+r,Math.max(...p.map(q=>q[1]))+r];return o}
	function cap(a,b,r,net,mask,kind,tag){return geom({a,b,r,net,mask,kind,tag})}
	function padGeom(f,p){const c=world(f,p.x,p.y),mask=p.drill?7:1,net=p.net==="NC"?`NC:${f.ref}.${p.n||p.x}`:p.net,tag=f.ref+"."+p.n;let o;
		if(p.shape==="circle"||p.type==="np_thru_hole")o=cap(c,c,p.w/2,net,mask,"pad",tag);
		else if(p.shape==="oval"){let a=p.w>p.h?(p.w-p.h)/2:0,b=p.h>p.w?(p.h-p.w)/2:0;o=cap(world(f,p.x-a,p.y-b),world(f,p.x+a,p.y+b),Math.min(p.w,p.h)/2,net,mask,"pad",tag)}
		else o=geom({poly:[[-1,-1],[1,-1],[1,1],[-1,1]].map(([x,y])=>world(f,p.x+x*p.w/2,p.y+y*p.h/2)),r:0,net,mask,kind:"pad",tag});
		return {...o,c,f,p}
	}
	for(const f of M.components)for(const p of f.pads){const o=padGeom(f,p);objects.push(o);pads.push(o)}
	function boxGap(a,b){return Math.hypot(Math.max(a.bb[0]-b.bb[2],b.bb[0]-a.bb[2],0),Math.max(a.bb[1]-b.bb[3],b.bb[1]-a.bb[3],0))}
	const gap=(a,b)=>baseDist(a,b)-a.r-b.r;
	const crystalNets=new Set(["XIN","XOUT","XTAL_OUT","GND"]);
	const repairBodyKeepouts=new Map();
	for(const [net,refs] of Object.entries(options.repairAvoidBodies||{})){
		if(!repair||!repair.has(net))throw Error("invalid repair body keepout net "+net);
		repairBodyKeepouts.set(net,refs.map(ref=>{
			const c=M.components.find(c=>c.ref===ref);if(!c?.body)throw Error("invalid repair body "+ref);
			const b=c.body;return geom({poly:[[b[0],b[1]],[b[2],b[1]],[b[2],b[3]],[b[0],b[3]]].map(p=>world(c,...p)),r:0,net:"KEEP",mask:7,kind:"keepout",tag:"repair-body-"+ref});
		}));
	}
	function repairBodyBlocked(o){return (repairBodyKeepouts.get(o.net)||[]).some(k=>boxGap(o,k)<.05&&gap(o,k)<.05-1e-6)}

	function portBlocked(o){return portKeepouts.some(k=>boxGap(o,k)<.05&&gap(o,k)<.05-1e-6)}
	function crystalBlocked(o){return !crystalNets.has(o.net)&&crystalKeepouts.some(k=>boxGap(o,k)<.05&&gap(o,k)<.05-1e-6)}
	function allowed(o){if(portBlocked(o)||crystalBlocked(o)||repairBodyBlocked(o))return false;for(const k of keepouts){if((o.mask&6)&&boxGap(o,k)<.05&&gap(o,k)<.05-1e-6)return false;} for(const k of topKeepouts){if(o.mask&1&&o.net!=="VREG_LX"&&o.net!=="1V1"&&boxGap(o,k)<.05&&gap(o,k)<.05-1e-6)return false;}if(o.bb[0]<.24||o.bb[1]<.24||o.bb[2]>W-.24||o.bb[3]>L-.24)return false;
		for(const t of objects){if(!(o.mask&t.mask))continue;let c=o.net!==t.net?clear:o.kind==="via"&&t.kind==="via"?clear:o.kind==="via"&&t.kind==="pad"?.06:0;if(!c)continue;if(boxGap(o,t)>=c)continue;if(gap(o,t)<c-1e-6)return false}return true}
	function addTrack(net,z,a,b,w,kind){if(dist(a,b)<1e-7)return;tracks.push({net,layer:layers[z],a,b,width:w,kind});objects.push(cap(a,b,w/2,net,1<<z,"track",`${kind}:${tracks.length}`))}
	function addVia(net,c,kind,size=.45,drill=.2){if(!Number.isFinite(size)||!Number.isFinite(drill)||drill<=0||size<=drill)throw Error("invalid via geometry");vias.push({net,c,size,drill,kind});objects.push(cap(c,c,size/2,net,7,"via",`${kind}:${vias.length}`))}
	function addEscape(p,c,kind){let t=cap(p.c,c,.05,p.net,1,"track","test"),v=cap(c,c,vr,p.net,7,"via","test");if(!allowed(t)||!allowed(v))return false;addTrack(p.net,0,p.c,c,.1,kind);addVia(p.net,c,kind);escape.set(p.tag,{c,mask:7});return true}
	// 銅箔を保守的に膨張させたグリッドを障害物とする。最終採否は連続座標の距離で判定する。
	const caches=new WeakMap();
	function raster(o,margin){
		let c=caches.get(o);if(!c){c=new Map();caches.set(o,c)}let k=margin.toFixed(4);if(c.has(k))return c.get(k);
		let out=[],x0=Math.max(0,Math.floor((o.bb[0]-margin)/G)),x1=Math.min(X-1,Math.ceil((o.bb[2]+margin)/G)),y0=Math.max(0,Math.floor((o.bb[1]-margin)/G)),y1=Math.min(Y-1,Math.ceil((o.bb[3]+margin)/G));
		for(let y=y0;y<=y1;y++)for(let x=x0;x<=x1;x++){const p=[x*G,y*G],d=o.poly?ppoly(p,o.poly):ptseg(p,o.a,o.b)-o.r;if(d<margin)out.push(y*X+x)}
		let ret=Int32Array.from(out);c.set(k,ret);return ret
	}
	function masks(net,w,core){
		const B=new Uint8Array(N*3),V=new Uint8Array(N);
		let edge=Math.ceil((.25+w/2)/G),ve=5;
		for(let y=0;y<Y;y++)for(let x=0;x<X;x++){const i=y*X+x;if(x<edge||x>=X-edge||y<edge||y>=Y-edge||core&&y*G>CUT-.35){B[i]=B[N+i]=B[2*N+i]=1}if(x<ve||x>=X-ve||y<ve||y>=Y-ve||core&&y*G>CUT-.5)V[i]=1}
		for(const o of objects){if(o.net!==net){const extra=localPhase&&options.localRasterMargin!==undefined?options.localRasterMargin:.025;if(!Number.isFinite(extra)||extra<0||extra>.025)throw Error("invalid local raster margin");const a=raster(o,clear+w/2+extra);for(let z=0;z<3;z++)if(o.mask&(1<<z))for(const i of a)B[z*N+i]=1}
			if(o.net!==net||o.kind==="pad"||o.kind==="via"){const a=raster(o,vr+(o.net!==net||o.kind==="via"?clear:.06)+.015);for(const i of a)V[i]=1}}
		for(const k of repairBodyKeepouts.get(net)||[]){for(const i of raster(k,w/2+.07)){B[i]=B[N+i]=B[2*N+i]=1}for(const i of raster(k,vr+.07))V[i]=1}
		for(const k of portKeepouts){for(const i of raster(k,w/2+.07)){B[i]=B[N+i]=B[2*N+i]=1}for(const i of raster(k,vr+.07))V[i]=1}
		if(!crystalNets.has(net))for(const k of crystalKeepouts){for(const i of raster(k,w/2+.07)){B[i]=B[N+i]=B[2*N+i]=1}for(const i of raster(k,vr+.07))V[i]=1}
		for(const k of keepouts){for(const i of raster(k,w/2+.07)){B[N+i]=1;B[2*N+i]=1}for(const i of raster(k,vr+.07))V[i]=1}for(const k of topKeepouts){if(net!=="VREG_LX"&&net!=="1V1")for(const i of raster(k,w/2+.07))B[i]=1;for(const i of raster(k,vr+.07))V[i]=1}return[B,V]
	}
	const dx=[1,-1,0,0,1,1,-1,-1],dy=[0,0,1,-1,1,-1,1,-1];
	function astar(B,V,s,g,critical){
		const D=new Float32Array(3*N);D.fill(1e9);const P=new Int32Array(3*N);P.fill(-1);const heap=[],cost=[];
		function push(k,f){let i=heap.length;heap.push(k);cost.push(f);while(i){let p=(i-1)>>1;if(cost[p]<=f)break;heap[i]=heap[p];cost[i]=cost[p];i=p}heap[i]=k;cost[i]=f}
		function pop(){const r=[heap[0],cost[0]],k=heap.pop(),f=cost.pop();if(heap.length){let i=0;while(2*i+1<heap.length){let j=2*i+1;if(j+1<heap.length&&cost[j+1]<cost[j])j++;if(cost[j]>=f)break;heap[i]=heap[j];cost[i]=cost[j];i=j}heap[i]=k;cost[i]=f}return r}
		const multi=Array.isArray(s),starts=multi?s:[s],goals=multi?g:[g],goalMask=new Map();
		for(const q of goals){const k=q.y*X+q.x;goalMask.set(k,(goalMask.get(k)||0)|q.mask)}
		const h=(x,y)=>{let best=Infinity;for(const q of goals){const a=Math.abs(x-q.x),b=Math.abs(y-q.y);best=Math.min(best,Math.max(a,b)+.41421356*Math.min(a,b))}return best};
		for(const q of starts)for(let z=0;z<3;z++)if(q.mask&(1<<z)){const k=z*N+q.y*X+q.x,v=multi?q.d/G:0;if(v<D[k]){D[k]=v;push(k,v+h(q.x,q.y))}}
		let end=-1,visits=0;while(heap.length&&visits++<250000){const[k,f]=pop(),z=Math.floor(k/N),i=k%N,x=i%X,y=Math.floor(i/X);if(f>D[k]+h(x,y)+.003)continue;if((goalMask.get(i)||0)&(1<<z)){end=k;break}
			for(let j=0;j<8;j++){let xx=x+dx[j],yy=y+dy[j];if(xx<0||xx>=X||yy<0||yy>=Y)continue;let m=z*N+yy*X+xx;if(B[m]||j>=4&&(B[z*N+y*X+xx]||B[z*N+yy*X+x]))continue;let v=D[k]+(j<4?1:1.41421356)*(critical?(z===0?1:1.22):(z===0?1.20:z===1&&dy[j]===0||z===2&&dx[j]===0?1.07:1));if(v+1e-5<D[m]){D[m]=v;P[m]=k;push(m,v+h(xx,yy))}}
			if(!V[i])for(let zz=0;zz<3;zz++)if(zz!==z){let m=zz*N+i,v=D[k]+(options.viaCost??22);if(!B[m]&&v<D[m]){D[m]=v;P[m]=k;push(m,v+h(x,y))}}
		}
		if(end<0)return null;let p=[];for(let k=end;k!==-1;k=P[k])p.push([k%X,Math.floor(k%N/X),Math.floor(k/N)]);p.reverse();return p.filter((v,i)=>i===0||i===p.length-1||v.some((x,j)=>x-p[i-1][j]!==p[i+1][j]-x))
	}
	function route(a,b,w,critical,onlyTop=false,layerMask=7){
		if(options.topOnly){onlyTop=true;layerMask=1}
		const wide=!!options.wideEndpoints&&(!options.wideLocalOnly||localPhase);
		if(onlyTop&&a.mask===1&&b.mask===1&&!escape.has(a.tag)&&!escape.has(b.tag)){
			const outward=(p)=>{let x=p.p.x,y=p.p.y;if(p.f.ref==="U1"){let dir=Math.abs(x)>Math.abs(y)?[Math.sign(x),0]:[0,Math.sign(y)];return [p.c,...[.35,.5,.65,.8,1].map(t=>world(p.f,x+dir[0]*t,y+dir[1]*t))]}return [p.c,...[[.35,0],[-.35,0],[0,.35],[0,-.35],[.6,0],[-.6,0],[0,.6],[0,-.6]].map(([u,v])=>[round(p.c[0]+u),round(p.c[1]+v)])]};
			const pointsA=outward(a),pointsB=outward(b);let best=null;
			for(const u of pointsA)for(const v of pointsB){
				const opts=[[u,v],[u,[u[0],v[1]],v],[u,[v[0],u[1]],v]];
				const dx=v[0]-u[0],dy=v[1]-u[1],m=Math.min(Math.abs(dx),Math.abs(dy));
				opts.push([u,[u[0]+Math.sign(dx)*m,u[1]+Math.sign(dy)*m],v],[u,[v[0]-Math.sign(dx)*m,v[1]-Math.sign(dy)*m],v]);
				for(const path of opts){const p=[a.c,...path,b.c],parts=p.slice(1).map((b,i)=>[p[i],b]).filter(([x,y])=>dist(x,y)>1e-7);const len=parts.reduce((s,[x,y])=>s+dist(x,y),0);
					if(best&&len>=best.len-1e-8)continue;if(parts.every(([x,y])=>allowed(cap(x,y,w/2,a.net,1,"track","exact"))))best={parts,len}}
			}
			if(best){for(const [u,v] of best.parts)addTrack(a.net,0,u,v,w,"local-exact");return true}
			if(options.exactLocalOnly)return false;
		}
		const net=a.net,ea=escape.get(a.tag)||a,eb=escape.get(b.tag)||b,core=a.c[1]<CUT&&b.c[1]<CUT,[B,V]=masks(net,w,core);
		if(options.noInner)B.fill(1,N,2*N);
		for(const [x0,y0,x1,y1] of options.blockRects||[])for(let z=0;z<3;z++)for(let yy=Math.max(0,Math.floor(y0/G));yy<=Math.min(Y-1,Math.ceil(y1/G));yy++)for(let xx=Math.max(0,Math.floor(x0/G));xx<=Math.min(X-1,Math.ceil(x1/G));xx++){B[z*N+yy*X+xx]=1;V[yy*X+xx]=1}
		if(onlyTop){B.fill(1,N);V.fill(1)}if(layerMask!==7){for(let z=0;z<3;z++)if(!(layerMask&(1<<z)))B.fill(1,z*N,(z+1)*N);V.fill(1)}function choices(e){let ret=[];const x0=Math.round(e.c[0]/G),y0=Math.round(e.c[1]/G);const reach=wide?.65:.15,steps=wide?7:1;for(let x=x0-steps;x<=x0+steps;x++)for(let y=y0-steps;y<=y0+steps;y++){if(x<0||y<0||x>=X||y>=Y)continue;let q=[round(x*G),round(y*G)],m=0;if(dist(q,e.c)>reach)continue;for(let z=0;z<3;z++)if(e.mask&(1<<z)&&!B[z*N+y*X+x]&&allowed(cap(e.c,q,w/2,net,1<<z,"track","start")))m|=1<<z;if(m)ret.push({x,y,mask:m,d:dist(q,e.c)})}return ret.sort((a,b)=>a.d-b.d)}
		let ca=choices(ea),cb=choices(eb);if(!ca.length||!cb.length)return false;
		const attempts=[];if(wide)attempts.push([ca,cb]);for(const s of ca.slice(0,2))for(const g of cb.slice(0,2))attempts.push([s,g]);
		for(const [s,g] of attempts){
			const p=astar(B,V,s,g,critical);if(!p)continue;let seg=[],vv=[];const pt=v=>[round(v[0]*G),round(v[1]*G)];
			seg.push([p[0][2],ea.c,pt(p[0])]);for(let i=1;i<p.length;i++){let a=p[i-1],b=p[i];if(a[2]!==b[2])vv.push(pt(a));else seg.push([a[2],pt(a),pt(b)])}seg.push([p.at(-1)[2],pt(p.at(-1)),eb.c]);
			if(seg.some(([z,a,b])=>dist(a,b)>1e-7&&!allowed(cap(a,b,w/2,net,1<<z,"track","route")))||vv.some(c=>!allowed(cap(c,c,vr,net,7,"via","route")))||vv.some((a,i)=>vv.slice(0,i).some(b=>dist(a,b)<.55-1e-6)))continue;
			for(const [z,a,b] of seg)addTrack(net,z,a,b,w,critical?"critical-draft":"route");for(const c of vv)addVia(net,c,"route");return true
		}return false
	}
	const groups=new Map();for(const p of pads){if(p.net.startsWith("NC:"))continue;if(!groups.has(p.net))groups.set(p.net,[]);groups.get(p.net).push(p)}
	// LXと重要な局所配線は一般配線より先に処理する。
	const getPad=t=>pads.find(p=>p.tag===t);
	// 固定配線（外部で設計したテンプレート）を障害物と接続済みとして先に登録する。
	if(options.fixed){for(const t of options.fixed.tracks)addTrack(t.net,layers.indexOf(t.layer),t.a,t.b,t.width,t.kind||"fixed");for(const x of options.fixed.vias)addVia(x.net,x.c,x.kind||"fixed",x.size,x.drill);for(const c of options.fixed.connect||[])preConnected.push(c)}
	// ST DS4260 Rev7 p.1の内部結線を明示的に使用する試験。銅箔だけの接続集計とは区別する。
	const internalLinks=[];
	if(options.usbInternalLinks){
		const u=M.components.find(c=>c.ref==="U5");
		if(u?.value!=="USBLC6-2SC6")throw Error("unverified U5 internal link");
		for(const [a,b,n] of [["U5.1","U5.6","USB_D_P"],["U5.3","U5.4","USB_D_N"]]){
			if(getPad(a)?.net!==n||getPad(b)?.net!==n)throw Error("invalid U5 internal link");
			internalLinks.push({net:n,a,b,source:"ST DS4260 Rev7 p.1"});preConnected.push([n,a,b]);
		}
	}
	function local(a,b,w,onlyTop){const p=getPad(a),q=getPad(b);if(!p||!q||p.net!==q.net)throw Error("local mismatch "+a+" "+b);const start=tracks.length;const ok=route(p,q,w,true,onlyTop);if(ok)preConnected.push([p.net,a,b]);localResults.push({net:p.net,a,b,ok,onlyTop,length:tracks.slice(start).reduce((s,t)=>s+dist(t.a,t.b),0)});return ok}
	function keepRect(b,tag){return geom({poly:[[b[0],b[1]],[b[2],b[1]],[b[2],b[3]],[b[0],b[3]]],r:0,net:"KEEP",mask:6,kind:"keepout",tag})}
	// 水晶本体・ランドの外周を回転後の多角形で保護する。GND面は維持する。
	if(plan||options.protectCrystal)for(const f of M.components.filter(c=>["X1","C22","C23","R14"].includes(c.ref))){
		const b=f.body.slice();for(const p of f.pads){b[0]=Math.min(b[0],p.x-p.w/2);b[1]=Math.min(b[1],p.y-p.h/2);b[2]=Math.max(b[2],p.x+p.w/2);b[3]=Math.max(b[3],p.y+p.h/2)}
		const m=.5;crystalKeepouts.push(geom({poly:[[b[0]-m,b[1]-m],[b[2]+m,b[1]-m],[b[2]+m,b[3]+m],[b[0]-m,b[3]+m]].map(p=>world(f,...p)),r:0,net:"KEEP",mask:7,kind:"keepout",tag:"crystal-"+f.ref}));
	}
	// ポートの隙間（ランド間）への全ネットの配線・ビアを禁止する。
	if(options.portGaps)for(const g of require("./port-gap-0116.cjs").gapRects(M)){const b=g.box;portKeepouts.push(geom({poly:[[b[0],b[1]],[b[2],b[1]],[b[2],b[3]],[b[0],b[3]]],r:0,net:"KEEP",mask:7,kind:"keepout",tag:"port-gap-"+g.ref}))}
	if(repair){
		for(const n of repair)if(!groups.has(n))throw Error("unknown repair net "+n);
		for(const k of prior.keepouts||[])keepouts.push(geom({poly:k.polygon,r:0,net:"KEEP",mask:6,kind:"keepout",tag:k.tag}));
		for(const k of prior.topKeepouts||[])topKeepouts.push(geom({poly:k.polygon,r:0,net:"KEEP",mask:1,kind:"keepout",tag:k.tag}));
		// 既存の非対象銅箔は全て固定する。接続性は末尾の幾何学検査で再計算する。
		const extend=new Set(options.repairExtendNets||[]);
		for(const n of extend)if(!repair.has(n))throw Error("invalid repair extension "+n);
		for(const t of prior.tracks)if(!repair.has(t.net)||extend.has(t.net))addTrack(t.net,layers.indexOf(t.layer),t.a,t.b,t.width,t.kind);
		for(const v of prior.vias)if(!repair.has(v.net)||extend.has(v.net))addVia(v.net,v.c,v.kind,v.size,v.drill);
		// 同一モデルの既存接続グループを引継ぎ、末尾の独立検査で実接続を再確認する。
		for(const n of extend)for(const g of prior.connectionGroups[n]||[])for(const tag of g.slice(1))preConnected.push([n,g[0],tag]);
		for(const tag of prior.groundStitch||[])stitch.add(tag);
		for(const tag of options.repairGroundTags||[]){
			const p=getPad(tag);if(!p||p.net!=="GND"||p.mask!==1)throw Error("invalid repair ground "+tag);
			stitch.delete(tag);let ok=false;
			for(let rr=.4;rr<=2.5&&!ok;rr+=.1)for(let a=0;a<360;a+=15){
				const q=[round(p.c[0]+rr*Math.cos(a*Math.PI/180)),round(p.c[1]+rr*Math.sin(a*Math.PI/180))];
				if(addEscape(p,q,"ground-stitch")){stitch.add(tag);ok=true;break}
			}
		}
		// CC等の低速信号では、必要な端子だけに表層スタブ＋通常ビアを追加できる。
		// 高速バスの試験ではU1のパッド座標系で引出しを試す。品質の合格は別途判定する。
		for(const tag of options.repairQfnEscapes||[]){
			const p=getPad(tag);if(!p||!["U1","U3"].includes(p.f.ref)||!repair.has(p.net))throw Error("invalid QFN escape "+tag);
			const u=p.p.x,v=p.p.y,rad=p.f.ref==="U3"?[2.15,2.4,2.65,2.9,3.15]:+p.p.n%2?[2.62,2.12,2.35,2.5,4.22,4.6,4.95,5.25]:[2.12,2.62,2.35,2.5,4.22,4.6,4.95,5.25];let ok=false;
			for(const rr of rad){
				for(const sh of [0,-.05,.05,-.1,.1]){const xy=Math.abs(u)>Math.abs(v)?[Math.sign(u)*rr,v+sh]:[u+sh,Math.sign(v)*rr];if(addEscape(p,world(p.f,...xy),"repair-qfn-escape")){ok=true;break}}
				if(ok)break;
			}
		}
		for(const [tag,strategy] of Object.entries(options.repairEscapes||{})){
			const p=getPad(tag);if(!p||!repair.has(p.net)||p.mask!==1)throw Error("invalid repair escape "+tag);
			let ok=false;
			for(const radius of [.6,.75,.9,1.05,1.2,1.35,1.5,1.75,2,2.25,2.5]){
				for(const a of strategy==="down"?[90,75,105,60,120,45,135]:strategy==="up"?[270,255,285,240,300,225,315]:strategy==="left"?[180,165,195,150,210]:strategy==="right"?[0,15,345,30,330]:[0,90,180,270,45,135,225,315]){
					const q=[round(p.c[0]+radius*Math.cos(a*Math.PI/180)),round(p.c[1]+radius*Math.sin(a*Math.PI/180))];
					if(addEscape(p,q,"repair-escape")){ok=true;break}
				}
				if(ok)break;
			}
		}
	}else if(!options.generic){
	const ind=M.components.find(c=>c.ref==="L1"),bb=ind.body,poly=[[bb[0],bb[1]],[bb[2],bb[1]],[bb[2],bb[3]],[bb[0],bb[3]]].map(p=>world(ind,...p)),bounds=[Math.min(...poly.map(p=>p[0]))-.1,Math.min(...poly.map(p=>p[1]))-.1,Math.max(...poly.map(p=>p[0]))+.1,Math.max(...poly.map(p=>p[1]))+.1];
	// 本体だけでなくL1ランド全体の直下を内層禁止領域に含める。
	const l1Bounds=pads.filter(p=>p.f.ref==="L1").map(p=>p.bb);for(const bb of l1Bounds){bounds[0]=Math.min(bounds[0],bb[0]-.1);bounds[1]=Math.min(bounds[1],bb[1]-.1);bounds[2]=Math.max(bounds[2],bb[2]+.1);bounds[3]=Math.max(bounds[3],bb[3]+.1)}
	// 回転後の外接矩形ではなく、部品ローカル座標の本体・ランドを包む回転矩形を試す。
	const localBounds=ind.body.slice();
	for(const p of ind.pads){localBounds[0]=Math.min(localBounds[0],p.x-p.w/2);localBounds[1]=Math.min(localBounds[1],p.y-p.h/2);localBounds[2]=Math.max(localBounds[2],p.x+p.w/2);localBounds[3]=Math.max(localBounds[3],p.y+p.h/2)}
	const l1Keep=(tag)=>options.rotatedL1Keepout?geom({poly:[[localBounds[0]-.1,localBounds[1]-.1],[localBounds[2]+.1,localBounds[1]-.1],[localBounds[2]+.1,localBounds[3]+.1],[localBounds[0]-.1,localBounds[3]+.1]].map(p=>world(ind,...p)),r:0,net:"KEEP",mask:6,kind:"keepout",tag}):keepRect(bounds,tag);
	topKeepouts.push(l1Keep("L1-top-copper-exclusion"));
	const lx=getPad("L1.2").net==="VREG_LX"?"L1.2":"L1.1",out=lx==="L1.2"?"L1.1":"L1.2";
	const lxOk=local("U1.48",lx,.15,true);
	// L1本体とLXの全ての表層配線直下を保守的な矩形に分割して禁止領域にする。
	keepouts.push(l1Keep("L1-body-and-lands"));
	const lxPad=getPad("U1.48");keepouts.push(keepRect([lxPad.bb[0]-.10,lxPad.bb[1]-.10,lxPad.bb[2]+.10,lxPad.bb[3]+.10],"LX-MCU-pad"));
	for(const t of tracks.filter(t=>t.net==="VREG_LX")){const r=t.width/2+.15;keepouts.push(keepRect([Math.min(t.a[0],t.b[0])-r,Math.min(t.a[1],t.b[1])-r,Math.max(t.a[0],t.b[0])+r,Math.max(t.a[1],t.b[1])+r],"LX-trace"))}
	// LXが未配線でも、端子直下に暫定keepoutを設ける。
	if(!lxOk){for(const p of [getPad("U1.48"),getPad(lx)])keepouts.push(keepRect([p.bb[0]-.15,p.bb[1]-.15,p.bb[2]+.15,p.bb[3]+.15],"LX-pad"))}
	const buckLocal=[["U1.50","C5.1",.1],[out,"C5.1",.2],["U1.49","C4.1",.15],["U1.47","C4.2",.15],["U1.47","C5.2",.15],["U1.46","C6.1",.1],["R5.2","C6.1",.1]];
	const buckOrder=options.buckLocalOrder||(options.outputFirst?[1,0,2,3,4,5,6]:[0,1,2,3,4,5,6]);
	if(buckOrder.length!==7||new Set(buckOrder).size!==7||buckOrder.some(i=>!Number.isInteger(i)||i<0||i>=7))throw Error("invalid buck local order");
	for(const i of buckOrder)local(...buckLocal[i],true);
	const clockLocal=[["U1.23","C18.1",.15],["U1.21","X1.1",.1],["X1.1","C22.1",.1],["U1.22","R14.1",.1],["R14.2","X1.3",.1],["X1.3","C23.1",.1]];
	const clockOrder=options.clockLocalOrder||[0,1,2,3,4,5];
	if(clockOrder.length!==6||new Set(clockOrder).size!==6||clockOrder.some(i=>!Number.isInteger(i)||i<0||i>=6))throw Error("invalid clock local order");
	for(const i of clockOrder)local(...clockLocal[i],true);
	// 両端のビアとc層枝線を一括試行し、失敗時は全銅箔を戻す。
	function innerPowerLink(p,q,w){
		const saved=[objects.length,tracks.length,vias.length],old=new Map(escape);
		const rollback=()=>{objects.length=saved[0];tracks.length=saved[1];vias.length=saved[2];escape.clear();for(const [k,v] of old)escape.set(k,v)};
		function sites(p){
			const out=[];
			for(const r of [.55,.7,.85,1,1.2,1.4,1.6,1.8])for(let a=0;a<360;a+=30){
				const z=[round(p.c[0]+r*Math.cos(a*Math.PI/180)),round(p.c[1]+r*Math.sin(a*Math.PI/180))];
				if(allowed(cap(p.c,z,w/2,p.net,1,"track","inner-power"))&&allowed(cap(z,z,vr,p.net,7,"via","inner-power")))out.push(z);
			}return out;
		}
		const aa=sites(p),bb=sites(q),pairs=[];
		for(const a of aa)for(const b of bb)if(dist(a,b)>=.55)pairs.push({a,b,cost:dist(p.c,a)+dist(q.c,b)+dist(a,b)});
		pairs.sort((a,b)=>a.cost-b.cost);
		for(const {a,b} of pairs.slice(0,12)){
			rollback();
			addTrack(p.net,0,p.c,a,w,"power-inner-escape");addVia(p.net,a,"power-inner-escape");
			if(!allowed(cap(q.c,b,w/2,q.net,1,"track","inner-power"))||!allowed(cap(b,b,vr,q.net,7,"via","inner-power")))continue;
			addTrack(q.net,0,q.c,b,w,"power-inner-escape");addVia(q.net,b,"power-inner-escape");
			escape.set(p.tag,{c:a,mask:2});escape.set(q.tag,{c:b,mask:2});
			if(route(p,q,w,true,false,2)){escape.set(p.tag,{c:a,mask:7});escape.set(q.tag,{c:b,mask:7});return true}
		}
		rollback();return false;
	}
	// ESD保護素子等のGND端子直近に、信号より先に局所ビアを確保する。ゾーン接続は未検証。
	for(const [tag,w,maxDistance] of options.earlyGroundLinks||[]){
		const p=getPad(tag);
		if(!p||p.net!=="GND"||p.mask!==1||![.15,.2,.25].includes(w)||!Number.isFinite(maxDistance)||maxDistance<.4||maxDistance>2)throw Error("invalid early ground link "+tag);
		let best=null;
		for(let rr=.4;rr<=maxDistance+1e-7;rr+=.05)for(let a=0;a<360;a+=15){
			const q=[round(p.c[0]+rr*Math.cos(a*Math.PI/180)),round(p.c[1]+rr*Math.sin(a*Math.PI/180))];
			if((p.c[1]<CUT)!==(q[1]<CUT)||!allowed(cap(p.c,q,w/2,"GND",1,"track","early-ground"))||!allowed(cap(q,q,vr,"GND",7,"via","early-ground")))continue;
			if(!best||dist(p.c,q)<best.length-1e-7)best={q,length:dist(p.c,q)};
		}
		if(best){addTrack("GND",0,p.c,best.q,w,"early-ground");addVia("GND",best.q,"early-ground");stitch.add(tag)}
		earlyGroundLinks.push({tag,w,maxDistance,ok:!!best,...best});
	}
	// 端子直近の短い電源枝線を幹線より先に配線する。幅は試験値であり電流容量は未評価。
	for(const [a,b,w] of options.earlyPowerLinks||[]){
		const p=getPad(a),q=getPad(b);if(!p||!q||p.net!==q.net||!["3V3","1V1","USB_VBUS","5V_SYS"].includes(p.net)||![.1,.15,.2].includes(w))throw Error("invalid power link "+a+" "+b);
		const start=tracks.length,vstart=vias.length,inner=(options.earlyPowerInnerTags||[]).includes(a);
		const ok=(options.forcePowerInnerTags||[]).includes(a)?innerPowerLink(p,q,w):route(p,q,w,true,!inner);if(ok)preConnected.push([p.net,a,b]);
		powerLinks.push({a,b,w,ok,length:tracks.slice(start).reduce((s,t)=>s+dist(t.a,t.b),0),vias:vias.length-vstart,layers:[...new Set(tracks.slice(start).map(t=>t.layer))].sort()});
	}
	// 固定ピッチで同時移動する2本の表層配線を探索する。端部の引出しも両線同時に検査する。
	// 単調な長手経路に限定した試験で、一般の差動ペアルータではない。
	function coupledPair(pair,inner=false){
		const ends=pair.map(([a,b])=>[getPad(a),getPad(b)]),w=.1;
		if(ends.some(([a,b])=>!a||!b||a.net!==b.net||a.mask!==1||b.mask!==1))throw Error("invalid coupled top endpoints");
		const nets=ends.map(e=>e[0].net),valid=["USB_D_N|USB_D_P","USB_DM|USB_DP"].includes(nets.slice().sort().join("|"));
		if(!valid)throw Error("invalid coupled top nets");
		const ys=ends[0][1].c[1]+ends[1][1].c[1]>ends[0][0].c[1]+ends[1][0].c[1]?1:-1;
		const masks2=nets.map(n=>masks(n,w,true)),reach=options.coupledFanoutReachByTag?.[pair[0][0]]??options.coupledFanoutReach??1.6,z=inner?1:0;
		const viaClear=vr+w/2+clear;
		const good=(a,b,n,layer=z)=>allowed(cap(a,b,w/2,n,1<<layer,"track","coupled"));
		const goodVia=(q,n)=>allowed(cap(q,q,vr,n,7,"via","coupled"));
		const compatible=(a,b,c,d)=>segdist(a,b,c,d)>=w+clear-1e-6;
		const grid=(x,y)=>[round(x*G),round(y*G)];
		let best=null,attempts=0;const offsetResults=[],stubCache=new Map();
		// ランドからの直線だけでなく短い45度/直角引出しを候補にする。
		function stubPaths(p,q,n){
			const key=n+":"+p.join(",")+":"+q.join(",");if(stubCache.has(key))return stubCache.get(key);
			const paths=[[p,q]];
			if(options.coupledBentFanout){
				const dx=q[0]-p[0],dy=q[1]-p[1],m=Math.min(Math.abs(dx),Math.abs(dy));
				paths.push([p,[p[0],q[1]],q],[p,[q[0],p[1]],q],[p,[round(p[0]+Math.sign(dx)*m),round(p[1]+Math.sign(dy)*m)],q],[p,[round(q[0]-Math.sign(dx)*m),round(q[1]-Math.sign(dy)*m)],q]);
			}
			const out=[];
			if(dist(p,q)<=reach&&(!inner||goodVia(q,n)))for(const path of paths){
				const parts=path.slice(1).map((b,i)=>[path[i],b]).filter(([a,b])=>dist(a,b)>1e-7),length=parts.reduce((s,[a,b])=>s+dist(a,b),0);
				if(length<=reach*1.4&&parts.every(([a,b])=>good(a,b,n,0)))out.push({parts,length});
			}
			out.sort((a,b)=>a.length-b.length);stubCache.set(key,out);return out;
		}
		const offsets=options.coupledOffsetsByTag?.[pair[0][0]]||options.coupledOffsets||(inner?[-6,6]:[-5,-4,-3,3,4,5]);
		for(const offset of offsets){
			const [off,oy]=Array.isArray(offset)?offset:[offset,0],pitch=Math.hypot(off,oy);
			if(!Number.isInteger(off)||!Number.isInteger(oy)||Math.abs(off)<3||pitch<(inner?5.5:3)||pitch>8)throw Error("invalid pair pitch");
			const lane=(x,y)=>[grid(x,y),grid(x+off,y+oy)];
			const insideGrid=(x,y)=>x>=0&&x<X&&x+off>=0&&x+off<X&&y>=0&&y<Y&&y+oy>=0&&y+oy<Y;
			const free=(x,y)=>insideGrid(x,y)&&!masks2[0][0][z*N+y*X+x]&&!masks2[1][0][z*N+(y+oy)*X+x+off];
			function stubs(end){
				const p=ends.map(e=>e[end].c),out=new Map(),r=Math.ceil(reach/G);
				for(let y=Math.round(p[0][1]/G)-r;y<=Math.round(p[0][1]/G)+r;y++)for(let x=Math.round(p[0][0]/G)-r;x<=Math.round(p[0][0]/G)+r;x++){
					if(!free(x,y))continue;
					const q=lane(x,y);
					if(q.some((v,i)=>dist(v,p[i])>reach))continue;
					const aa=stubPaths(p[0],q[0],nets[0]),bb=stubPaths(p[1],q[1],nets[1]);let best=null;
					for(const a of aa)for(const b of bb){
						if(a.parts.some(([u,v])=>b.parts.some(([r,s])=>!compatible(u,v,r,s))))continue;
						if(inner&&(a.parts.some(([u,v])=>ptseg(q[1],u,v)<viaClear-1e-6)||b.parts.some(([u,v])=>ptseg(q[0],u,v)<viaClear-1e-6)))continue;
						const length=[a.length,b.length],cost=a.length+b.length+Math.abs(a.length-b.length);
						if(!best||cost<best.cost)best={x,y,length,cost,parts:[a.parts,b.parts]};
					}
					if(best)out.set(y*X+x,best);
				}return out;
			}
			const starts=stubs(0),goals=stubs(1);const stats={offset:[off,oy],starts:starts.size,goals:goals.size,reachable:0,accepted:0};offsetResults.push(stats);if(!starts.size||!goals.size)continue;
			const D=new Float64Array(N);D.fill(Infinity);const P=new Int32Array(N);P.fill(-1);
			for(const [k,p] of starts)D[k]=p.cost;
			const y0=ys>0?Math.min(...[...starts.values()].map(p=>p.y)):Math.max(...[...starts.values()].map(p=>p.y));
			const y1=ys>0?Math.max(...[...goals.values()].map(p=>p.y)):Math.min(...[...goals.values()].map(p=>p.y));
			if((y1-y0)*ys<0)continue;
			for(let y=y0;y*ys<=y1*ys;y+=ys)for(let x=0;x<X;x++){
				const k=y*X+x;if(!Number.isFinite(D[k]))continue;
				for(const dx of [-1,0,1]){
					const xx=x+dx,yy=y+ys;if(!free(xx,yy)||dx&&(!free(xx,y)||!free(x,yy)))continue;
					if(oy!==0){const a=lane(x,y),b=lane(xx,yy);if(!compatible(a[0],b[0],a[1],b[1]))continue}
					const v=D[k]+2*G*Math.hypot(dx,1),j=yy*X+xx;
					if(v<D[j]-1e-9){D[j]=v;P[j]=k}
				}
			}
			const sorted=[...goals].filter(([k])=>Number.isFinite(D[k])).sort((a,b)=>D[a[0]]+a[1].cost-D[b[0]]-b[1].cost);
			stats.reachable=sorted.length;
			for(const [k] of sorted.slice(0,20)){
				attempts++;
				let path=[];for(let j=k;j>=0;j=P[j])path.push([j%X,Math.floor(j/X)]);path.reverse();
				path=path.filter((p,i)=>i===0||i===path.length-1||p.some((v,j)=>v-path[i-1][j]!==path[i+1][j]-v));
				const first=path[0],last=path.at(-1),sp=starts.get(first[1]*X+first[0]),gp=goals.get(last[1]*X+last[0]);if(!sp||!gp)continue;
				const points=nets.map((n,i)=>path.map(([x,y])=>lane(x,y)[i]));
				const seg=points.map((p,i)=>[...sp.parts[i].map(([a,b])=>[a,b,0]),...p.slice(1).map((v,i)=>[p[i],v,z]),...gp.parts[i].slice().reverse().map(([a,b])=>[b,a,0])].filter(([a,b])=>dist(a,b)>1e-7));
				if(seg.some((ss,i)=>ss.some(([a,b,z])=>!good(a,b,nets[i],z)))||seg[0].some(([a,b,z])=>seg[1].some(([c,d,t])=>z===t&&!compatible(a,b,c,d))))continue;
				const vv=inner?points.map(p=>[p[0],p.at(-1)]):[[],[]];
				if(inner&&(vv.some(a=>dist(a[0],a[1])<2*vr+clear-1e-6)||vv[0].some(a=>vv[1].some(b=>dist(a,b)<2*vr+clear-1e-6))||vv.some((a,i)=>a.some(q=>seg[1-i].some(([c,d])=>ptseg(q,c,d)<viaClear-1e-6)))))continue;
				const length=seg.map(ss=>ss.reduce((s,[a,b])=>s+dist(a,b),0)),parallel=path.slice(1).reduce((s,p,i)=>s+G*dist(p,path[i]),0),delta=Math.abs(length[0]-length[1]);
				if(parallel<(options.coupledMinParallel??.3))continue;
				const score=length[0]+length[1]+3*delta;
				stats.accepted++;
				if(!best||score<best.score)best={seg,vv,length,parallel,delta,score,pitch:pitch*G,offset:[off,oy]};
			}
		}
		if(!best)return {ok:false,attempts,offsetResults};
		const results=pair.map(([a,b],i)=>({a,b,net:nets[i],ok:true,length:best.length[i],vias:inner?2:0,layers:inner?["F.Cu","In2.Cu"]:["F.Cu"]}));
		for(let i=0;i<2;i++){for(const [a,b,z] of best.seg[i])addTrack(nets[i],z,a,b,w,inner?"usb-coupled-inner":"usb-coupled-top");for(const q of best.vv[i])addVia(nets[i],q,"usb-coupled-inner");preConnected.push([nets[i],...pair[i]])}
		return {ok:true,attempts,offsetResults,results,lengthDelta:best.delta,parallelLength:best.parallel,pitch:best.pitch,offset:best.offset};
	}
	// 差動ペアの2本を一組として予約し、片方でも失敗したら両方を巻き戻す。
	// 逐次探索の試験であり、等長・インピーダンス・帰還経路の成立は別判定。
	for(const pair of options.reserveUsbPairs||[]){
		if(!Array.isArray(pair)||pair.length!==2)throw Error("invalid USB reservation");
		const coupledInnerTrial=(options.coupledInnerTags||[]).includes(pair[0][0]);let coupledDiagnostic=null;
		if(coupledInnerTrial||(options.coupledTopTags||[]).includes(pair[0][0])){
			const trial=coupledPair(pair,coupledInnerTrial);coupledDiagnostic=trial;
			if(trial.ok||!options.coupledFallback){reservedPairs.push({pair,...trial,results:trial.results||[],lengthDelta:trial.lengthDelta??null,qualityAccepted:false,method:coupledInnerTrial?"coupled-inner":"coupled-top"});continue}
		}
		const saved=[objects.length,tracks.length,vias.length,preConnected.length],savedEscape=new Map(escape),results=[];
		for(const [a,b] of pair){
			const p=getPad(a),q=getPad(b);if(!p||!q||p.net!==q.net||!["USB_D_P","USB_D_N","USB_DP","USB_DM"].includes(p.net))throw Error("invalid USB link "+a+" "+b);
			const mcuInner=!!options.reserveUsbInner&&["USB_DP","USB_DM"].includes(p.net),inner=mcuInner||(options.reserveUsbPreInnerTags||[]).includes(a),start=tracks.length,vstart=vias.length;
			let escaped=true;
			if(mcuInner&&options.reserveUsbQfnEscape){
				const z=[p,q].find(p=>p.f.ref==="U1");escaped=false;
				if(z){const u=z.p.x,v=z.p.y;for(const rr of (options.usbQfnRadii?.[z.tag]||(+z.p.n%2?[2.62,2.12,2.35,2.5,4.22,4.6,4.95]:[2.12,2.62,2.35,2.5,4.22,4.6,4.95]))){
					for(const sh of [0,-.05,.05,-.1,.1]){const xy=Math.abs(u)>Math.abs(v)?[Math.sign(u)*rr,v+sh]:[u+sh,Math.sign(v)*rr];if(addEscape(z,world(z.f,...xy),"usb-pair-escape")){escaped=true;break}}
					if(escaped)break;
				}}
			}
			const coupledInner=mcuInner&&!!options.reserveUsbResistorEscape;
			if(coupledInner&&escaped){
				const z=[p,q].find(p=>["R3","R4"].includes(p.f.ref));escaped=false;
				if(z)for(const rr of [.55,.7,.85,1,1.2,1.4,1.6]){
					for(const a of options.usbResistorEscapeAngles?.[z.tag]||[0,45,315,90,270,135,225,180]){
						const t=a*Math.PI/180,xy=world(z.f,z.p.x+rr*Math.cos(t),z.p.y+rr*Math.sin(t));
						if(addEscape(z,xy,"usb-resistor-escape")){escaped=true;break}
					}if(escaped)break;
				}
				if(escaped){for(const z of [p,q]){if(!escape.has(z.tag)){escaped=false;break}escape.get(z.tag).mask=2}}
			}
			const ok=escaped&&route(p,q,.1,true,!inner,coupledInner?2:7);
			if(coupledInner)for(const z of [p,q])if(escape.has(z.tag))escape.get(z.tag).mask=7;
			if(ok)preConnected.push([p.net,a,b]);
			results.push({a,b,net:p.net,ok,length:tracks.slice(start).reduce((s,t)=>s+dist(t.a,t.b),0),vias:vias.length-vstart,layers:[...new Set(tracks.slice(start).map(t=>t.layer))].sort()});
		}
		const nets=results.map(x=>x.net).sort().join("|"),valid=nets==="USB_D_N|USB_D_P"||nets==="USB_DM|USB_DP";
		if(!valid)throw Error("invalid USB pair nets");
		const ok=results.every(r=>r.ok)&&results[0].vias===results[1].vias&&results[0].layers.join()===results[1].layers.join();
		if(!ok){objects.length=saved[0];tracks.length=saved[1];vias.length=saved[2];preConnected.length=saved[3];escape.clear();for(const [k,v] of savedEscape)escape.set(k,v)}
		reservedPairs.push({pair,ok,results,lengthDelta:ok?Math.abs(results[0].length-results[1].length):null,qualityAccepted:false,...(coupledDiagnostic?{coupledDiagnostic}: {})});
	}
	if(options.localOnly)return {tracks:normalizeTracks(tracks),vias,localResults,powerLinks,reservedPairs,earlyGroundLinks,keepouts:keepouts.map(k=>({tag:k.tag,polygon:k.poly})),topKeepouts:topKeepouts.map(k=>({tag:k.tag,polygon:k.poly})),crystalKeepouts:crystalKeepouts.map(k=>({tag:k.tag,polygon:k.poly})),usbPortReverse:!!options.usbPortReverse,localOnly:true};

	// 既存の成立済みネットを、変更後の障害物・禁止領域に適合する場合だけ保持する。
	}
	localPhase=false;
	if(prior&&!repair){
		const excluded=new Set(["GND","1V1","VREG_LX","VREG_AVDD","XIN","XOUT","XTAL_OUT"]);
		const seedOrder=["USB_D_P","USB_D_N","USB_DP","USB_DM","QSPI_SCLK","QSPI_SD0","QSPI_SD1","QSPI_SD2","QSPI_SD3","QSPI_SS","FLASH_CS","CC1","CC2","USB_VBUS","5V_SYS","SE_SDA","SE_SCL","LED_CTL","LED_DIN",...Object.keys(prior.connectionGroups).filter(n=>!["USB_D_P","USB_D_N","USB_DP","USB_DM","QSPI_SCLK","QSPI_SD0","QSPI_SD1","QSPI_SD2","QSPI_SD3","QSPI_SS","FLASH_CS","CC1","CC2","USB_VBUS","5V_SYS","SE_SDA","SE_SCL","LED_CTL","LED_DIN"].includes(n))];
		for(const n of seedOrder){
			if(excluded.has(n)||!prior.connectionGroups[n]||mode===0&&prior.connectionGroups[n].length!==1)continue;
			const a=objects.length,t=tracks.length,v=vias.length;let ok=true;
			for(const t of prior.tracks.filter(t=>t.net===n)){let z=layers.indexOf(t.layer);if(!allowed(cap(t.a,t.b,t.width/2,n,1<<z,"track","seed"))){ok=false;break}addTrack(n,z,t.a,t.b,t.width,"preserved-"+t.kind)}
			if(ok)for(const v of prior.vias.filter(v=>v.net===n)){if(!allowed(cap(v.c,v.c,(v.size??.45)/2,n,7,"via","seed"))){ok=false;break}addVia(n,v.c,"preserved-"+v.kind,v.size,v.drill)}
			if(!ok){objects.length=a;tracks.length=t;vias.length=v;seedResults.push([n,false]);continue}
			seeded.add(n);seedResults.push([n,true]);for(const g of prior.connectionGroups[n])for(const tag of g.slice(1))preConnected.push([n,g[0],tag]);
			// 既存のファンインを端点として再利用できる場合は記録する。
			for(const p of pads.filter(p=>p.net===n&&p.f.ref==="U1")){
				const near=prior.tracks.filter(t=>t.net===n&&["fan-in","fan-out"].includes(t.kind)).find(t=>dist(t.a,p.c)<1e-5);
				if(near&&prior.vias.some(v=>v.net===n&&dist(v.c,near.b)<1e-5))escape.set(p.tag,{c:near.b,mask:7});
			}
		}
	}

	// QFNの内側に交互の半径で通常ビアを配置する。
	function fanOut(net=null){for(const p of pads .filter(p=>(net===null||p.net===net)&&!seeded.has(p.net)&&p.f.ref==="U1"&&/^(GP\d+|SE_SDA|SE_SCL|LED_CTL|VBUS_SENSE|SWCLK|SWDIO|RUN)$/.test(p.net)).sort((a,b)=>+a.p.n-+b.p.n)){
		const u=p.p.x,v=p.p.y,rad=+p.p.n%2?[2.62,2.12,2.35,2.5]:[2.12,2.62,2.35,2.5];let ok=false;
		for(const rr of [...rad,4.22,4.6,4.95,5.25]){for(const s of [0,-.05,.05,-.1,.1]){const xy=Math.abs(u)>Math.abs(v)?[Math.sign(u)*rr,v+s]:[u+s,Math.sign(v)*rr];if(addEscape(p,world(p.f,...xy),rr<3?"fan-in":"fan-out")){ok=true;break}}if(ok)break}
	}
	}
	if(!plan&&!repair&&!options.noFanOut)fanOut();	// noFanOutは手配線用にU1の自動ファンアウトを止める。
	// GND端子をゾーンに接続する候補ビア。ゾーン自体は未充填。
	function groundStitches(localOnly=false){for(const p of pads.filter(p=>p.net==="GND"&&!stitch.has(p.tag)&&(!localOnly||["U1","U4","U5","X1","C1","C2","C3","C4","C5","C6","C18","C22","C23","J1"].includes(p.f.ref)))){
		if(p.mask===7){stitch.add(p.tag);continue}let ok=false;
		if(options.groundShare){for(const b of pads.filter(q=>q.net==="GND"&&q!==p&&(q.mask===7||stitch.has(q.tag))).sort((a,b)=>dist(p.c,a.c)-dist(p.c,b.c)).slice(0,5)){if(dist(p.c,b.c)<4&&route(p,b,.1,false,true)){stitch.add(p.tag);ok=true;break}}}
		for(let rr=.4;rr<=3.05&&!ok;rr+=.1)for(let a=0;a<360&&!ok;a+=15){const q=[round(p.c[0]+rr*Math.cos(a*Math.PI/180)),round(p.c[1]+rr*Math.sin(a*Math.PI/180))];if((p.c[1]<CUT)!==(q[1]<CUT))continue;if(addEscape(p,q,"ground-stitch")){stitch.add(p.tag);ok=true;break}}
	}
	}
	// 密集電源端子の合法引出しを他のGND接続・電源幹線より先に確保する。
	const earlyPowerEscapes=[];
	for(const tag of options.earlyPowerEscapes||[]){
		if(!plan||repair)throw Error("early power escape requires priority trial");
		const p=getPad(tag);if(!p||!["3V3","1V1"].includes(p.net)||!["U1","U3"].includes(p.f.ref))throw Error("invalid early power escape "+tag);
		const u=p.p.x,v=p.p.y,rad=p.f.ref==="U3"?[2.15,2.4,2.65,2.9,3.15,1,.85,.7]:[2.12,2.35,2.62,2.5,4.22,4.6,4.95,5.25];let ok=false;
		for(const rr of rad){for(const sh of [0,-.05,.05,-.1,.1]){
			const xy=Math.abs(u)>Math.abs(v)?[Math.sign(u)*rr,v+sh]:[u+sh,Math.sign(v)*rr];
			if(addEscape(p,world(p.f,...xy),"early-power-escape")){ok=true;break}
		}if(ok)break}
		earlyPowerEscapes.push({tag,ok});
	}
	if(!repair&&!options.groundShare)groundStitches(!!plan);
	const critical=["USB_D_P","USB_D_N","USB_DP","USB_DM","CC1","CC2","XIN","XOUT","XTAL_OUT","QSPI_SCLK","QSPI_SD0","QSPI_SD1","QSPI_SD2","QSPI_SD3","QSPI_SS","FLASH_CS","VREG_LX","VREG_AVDD","1V1","USB_VBUS","5V_SYS","SE_SDA","SE_SCL","LED_DIN","LED_CTL"];
	const priority=["USB_D_P","USB_D_N","USB_DP","USB_DM","CC1","CC2","XIN","XOUT","XTAL_OUT","QSPI_SCLK","QSPI_SD0","QSPI_SD1","QSPI_SD2","QSPI_SD3","QSPI_SS","FLASH_CS","VREG_LX","VREG_AVDD","1V1","USB_VBUS","5V_SYS","SE_SDA","SE_SCL","LED_CTL","LED_DIN",...(mode===1?["3V3"]:[])];const legacyOrder=[...priority,...[...groups.keys()].filter(n=>n!=="GND"&&n!=="3V3"&&!priority.includes(n)),...(mode===1?[]:["3V3"])];
	const order=repair?[...repair]:plannedOrder||legacyOrder,routeConnections=[],failed=[];
	let active=null,blocked=false;
	// P0の局所配線に失敗した場合、他層で接続できても局所品質条件は満たさない。
	function finishGroup(g){
		const incomplete=failed.filter(f=>g.nets.includes(f.net)).map(f=>f.net);
		const localFailures=localResults.filter(q=>!q.ok&&g.id===(["XIN","XOUT","XTAL_OUT"].includes(q.net)?"crystal":"buck")).map(q=>({a:q.a,b:q.b,net:q.net}));
		const pass=!incomplete.length&&!localFailures.length;
		// 呼出側が供給する独立中心線監査を品質ゲートに使用する。未評価の場合は合格にしない。
		const review=g.id==="usb-data"&&options.usbGeometryReview?options.usbGeometryReview(M,{tracks,vias,connectionGroups:{},copperConnectionGroups:{},usbPortReverse:!!options.usbPortReverse}):null;
		phaseLog.push({id:g.id,priority:g.priority,incomplete,localFailures,connectionGatePassed:pass,...(review?{usbGeometryReview:review,geometryGatePassed:review.geometryPassed}:{}),accepted:false});
		return pass&&(!review||review.geometryPassed);
	}
	for(const net of order){
		if(plan){
			const g=plan.groups.find(g=>g.nets.includes(net));
			if(active!==g){
				if(active){
					const pass=finishGroup(active);
					if(strict&&!pass){blocked=true;break}
				}
				active=g;
			}
			fanOut(net);
		}
		let sets=(groups.get(net)||[]).map(p=>[p]),bad=new Set(),attempt=0;for(const [n,a,b] of preConnected.filter(p=>p[0]===net)){const i=sets.findIndex(s=>s.some(p=>p.tag===a)),j=sets.findIndex(s=>s.some(p=>p.tag===b));if(i>=0&&j>=0&&i!==j){sets[i].push(...sets[j]);sets.splice(j,1)}}
		while(sets.length>1&&attempt++<Math.max(10,(groups.get(net)||[]).length*3)){
			let best=null;for(let i=0;i<sets.length;i++)for(let j=i+1;j<sets.length;j++)for(const a of sets[i])for(const b of sets[j]){const key=[a.tag,b.tag].sort().join("|");if(bad.has(key))continue;let cost=dist(a.c,b.c)+((a.c[1]<CUT)!==(b.c[1]<CUT)?100:0);if(!best||cost<best.cost)best={a,b,i,j,cost,key}}
			if(!best)break;const{a,b,i,j,key}=best,w=["USB_VBUS","5V_SYS"].includes(net)?.2:["3V3","1V1","VREG_LX"].includes(net)?.15:.1;
			if(route(a,b,w,critical.includes(net),options.repairTopOnly||["VREG_LX","XIN","XOUT","XTAL_OUT"].includes(net))){sets[i].push(...sets[j]);sets.splice(j,1);routeConnections.push([net,a.tag,b.tag])}else bad.add(key)
		}
		if(sets.length>1)failed.push({net,groups:sets.map(g=>g.map(p=>p.tag))})
	}
	if(plan&&!blocked&&active&&!finishGroup(active)&&strict)blocked=true;
	if(plan&&!blocked&&!repair)groundStitches();
	if(options.groundShare&&!repair)groundStitches(false);
	// GNDの直接接続・ゾーンへの接続候補を増やす。
	for(const p of (groups.get("GND")||[]).filter(p=>!repair&&!blocked&&!stitch.has(p.tag))){for(const b of (groups.get("GND")||[]).filter(p=>stitch.has(p.tag)).sort((a,b)=>dist(p.c,a.c)-dist(p.c,b.c)).slice(0,4)){if(route(p,b,.1,false)){stitch.add(p.tag);break}}}
	// 切断線の近くで、各側のGNDゾーンに直接接続予定のPTHまたはビアを結ぶ。
	const grounded=(groups.get("GND")||[]).filter(p=>p.mask===7||escape.has(p.tag));
	const nearCore=grounded.filter(p=>p.c[1]<CUT),nearTail=grounded.filter(p=>p.c[1]>CUT);
	const bridgePairs=nearCore.flatMap(a=>nearTail.map(b=>({a,b,cost:dist((escape.get(a.tag)||a).c,(escape.get(b.tag)||b).c)}))).sort((a,b)=>a.cost-b.cost);
	let bridge=repair?prior.groundBridge:false,bridgeTerminals=repair?prior.groundBridgeTerminals:null,bridgeLength=repair?prior.groundBridgeLength:0;
	for(const {a,b} of bridgePairs.slice(0,blocked||repair?0:24)){const start=tracks.length;if(route(a,b,.2,false)){bridge=true;bridgeTerminals=[a.tag,b.tag];bridgeLength=tracks.slice(start).reduce((s,t)=>s+dist(t.a,t.b),0);break}}

	const duplicateSegments=tracks.length;tracks.splice(0,tracks.length,...normalizeTracks(tracks));
	// 独立の全銅箔ペア検査と接続グループ集計。GNDゾーンは充填前なので接続を仮定しない。
	const parent=objects.map((_,i)=>i);function find(i){while(parent[i]!==i){parent[i]=parent[parent[i]];i=parent[i]}return i}
	let violation=[],short=[],viaGap=[],viaInPad=[],outside=[];
	for(let i=0;i<objects.length;i++){
		let a=objects[i];if(a.bb[0]<-1e-6||a.bb[1]<-1e-6||a.bb[2]>W+1e-6||a.bb[3]>L+1e-6)outside.push(a.tag);
		for(let j=0;j<i;j++){let b=objects[j];if(!(a.mask&b.mask)||boxGap(a,b)>.100001)continue;let g=gap(a,b);
			if(a.net===b.net&&g<=1e-5)parent[find(i)]=find(j);
			if(a.net!==b.net&&g<.1-1e-5){let v=[a.tag,b.tag,a.net,b.net,round(g)];violation.push(v);if(g<=1e-6)short.push(v)}
			if(a.kind==="via"&&b.kind==="via"&&g<.1-1e-5)viaGap.push([a.tag,b.tag,round(g)]);
			if((a.kind==="via"&&b.kind==="pad"||a.kind==="pad"&&b.kind==="via")&&g<=1e-6)viaInPad.push([a.tag,b.tag])
		}
	}
	function collectConnections(){const con={};for(let i=0;i<pads.length;i++){let p=pads[i];if(p.net.startsWith("NC:"))continue;con[p.net]??={};let k=find(i);(con[p.net][k]??=[]).push(p.tag)}return con}
	const copperCon=collectConnections(),copperConnectionGroups=Object.fromEntries(Object.entries(copperCon).map(([n,g])=>[n,Object.values(g)]));
	for(const {a,b} of internalLinks)parent[find(pads.findIndex(p=>p.tag===a))]=find(pads.findIndex(p=>p.tag===b));
	const con=collectConnections();
	const incomplete=Object.fromEntries(Object.entries(con).filter(([n,g])=>n!=="GND"&&Object.keys(g).length>1).map(([n,g])=>[n,Object.values(g)]));
	const keepoutViolations=[];for(const k of keepouts)for(const o of objects)if(o.mask&6&&boxGap(o,k)<.05&&gap(o,k)<.05-1e-6)keepoutViolations.push([k.tag,o.tag,round(gap(o,k))]);return {width:W,length:L,cut:CUT,tracks,vias,seedResults,earlyPowerEscapes,powerLinks,reservedPairs,internalLinks,copperConnectionGroups,usbPortReverse:!!options.usbPortReverse,repairTrial:repair?{targets:[...repair],topOnly:!!options.repairTopOnly}:null,normalization:{exactDuplicateSegmentsRemoved:duplicateSegments-tracks.length,geometrySetUnchanged:true,partialOverlapNotModified:true},priorityTrial:plan||options.protectCrystal?{strict,blocked,order,phaseLog,repairOnly:!plan,qualityAccepted:false,crystalKeepouts:crystalKeepouts.map(k=>({tag:k.tag,polygon:k.poly})),crystalViolations:objects.filter(o=>o.kind!=="pad"&&crystalBlocked(o)).map(o=>o.tag)}:null,keepouts:keepouts.map(k=>({tag:k.tag,polygon:k.poly})),topKeepouts:topKeepouts.map(k=>({tag:k.tag,polygon:k.poly})),localResults,earlyGroundLinks,groundStitch:[...stitch],groundBridge:bridge,groundBridgeTerminals:bridgeTerminals,groundBridgeLength:bridgeLength,connectionGroups:Object.fromEntries(Object.entries(con).map(([n,g])=>[n,Object.values(g)])),validation:{keepoutViolations,internalLinksUsed:internalLinks.length,copperNonGroundComplete:Object.entries(copperConnectionGroups).filter(([n,g])=>n!=="GND"&&g.length===1).length,nonGroundComplete:Object.keys(con).length-1-Object.keys(incomplete).length,nonGroundTotal:Object.keys(con).length-1,incomplete,minRemaining:Object.values(incomplete).reduce((s,g)=>s+g.length-1,0),clearanceViolations:violation,shorts:short,viaSpacing:viaGap,viaInPad,outside,groundStitch:stitch.size,groundPads:(groups.get("GND")||[]).length,zoneFilled:false,formalDRC:false,fanIn:vias.filter(v=>v.kind.endsWith("fan-in")).length,fanOut:vias.filter(v=>v.kind.endsWith("fan-out")).length,segments:tracks.length,vias:vias.length,cutCrossings:tracks.filter(t=>(t.a[1]<CUT)!==(t.b[1]<CUT)).map(t=>[t.net,t.layer])}}
}
module.exports={routeModel,priorityOrder,normalizeTracks};
if(require.main===module){
const fs=require("node:fs"),path=require("node:path");const p=__dirname;const M=JSON.parse(fs.readFileSync(path.join(p,"pcb-14.8-rgb-model.json"),"utf8"));const prior=JSON.parse(fs.readFileSync(path.join(p,"0115-baseline-routes.json"),"utf8"));const r=routeModel(M,prior,0);r.selection={"name":"preserve-local-all-expanded-keepout-short-ground-bridge","baseline":"0115-baseline-routes.json","expandedKeepout":true};fs.writeFileSync(path.join(p,"0116-legacy-draft-trial.json"),JSON.stringify(r)+"\n");
}
