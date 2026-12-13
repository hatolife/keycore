// 0116: 中心線グラフによる配線品質の定量診断。正式DRC・電気解析の代替ではない。
function auditRouting(M,R){
	const layers=["F.Cu","In2.Cu","B.Cu"],eps=1e-6,round=x=>Math.round(x*1e6)/1e6;
	const len=(a,b)=>Math.hypot(a[0]-b[0],a[1]-b[1]),sub=(a,b)=>[a[0]-b[0],a[1]-b[1]],cross=(a,b)=>a[0]*b[1]-a[1]*b[0],dot=(a,b)=>a[0]*b[0]+a[1]*b[1];
	const rot=(x,y,a)=>{const t=-a*Math.PI/180;return [x*Math.cos(t)-y*Math.sin(t),x*Math.sin(t)+y*Math.cos(t)]};
	const world=(c,x,y)=>{const v=rot(x,y,c.a);return [round(c.x+v[0]),round(c.y+v[1])]};
	const local=(c,p)=>rot(p[0]-c.x,p[1]-c.y,-c.a);
	const pads=M.components.flatMap(c=>c.pads.filter(p=>p.net!=="NC").map(p=>({tag:c.ref+"."+p.n,net:p.net,q:world(c,p.x,p.y),layers:p.drill?layers:["F.Cu"]})));
	const nets=[...new Set(pads.map(p=>p.net))];
	const at=(a,b,t)=>[round(a[0]+(b[0]-a[0])*t),round(a[1]+(b[1]-a[1])*t)];
	const param=(p,a,b)=>{const v=sub(b,a);return dot(sub(p,a),v)/(dot(v,v)||1)};
	const on=(p,a,b)=>{const t=param(p,a,b);return t>=-eps&&t<=1+eps&&len(p,at(a,b,t))<2*eps};
	const key=t=>JSON.stringify([t.net,t.layer,t.width,[t.a,t.b].sort((a,b)=>a[0]-b[0]||a[1]-b[1])]);
	const keys=new Set(),duplicates=R.tracks.filter(t=>{const k=key(t);if(keys.has(k))return true;keys.add(k);return false});
	const reports={},paths={};
	function graphFor(net){
		const tracks=R.tracks.filter(t=>t.net===net),vias=R.vias.filter(v=>v.net===net),ps=pads.filter(p=>p.net===net),splits=tracks.map(t=>[0,1]);
		let partialOverlapPairs=0;
		for(let i=0;i<tracks.length;i++)for(let j=0;j<i;j++){
			const a=tracks[i],b=tracks[j];if(a.layer!==b.layer)continue;
			const u=sub(a.b,a.a),v=sub(b.b,b.a),w=sub(b.a,a.a),den=cross(u,v);
			if(Math.abs(den)>eps*eps){
				const t=cross(w,v)/den,s=cross(w,u)/den;
				if(t>=-eps&&t<=1+eps&&s>=-eps&&s<=1+eps){splits[i].push(Math.min(1,Math.max(0,t)));splits[j].push(Math.min(1,Math.max(0,s)))}
			}else if(Math.abs(cross(w,u))<=eps*Math.max(len(a.a,a.b),eps)){
				const t0=param(b.a,a.a,a.b),t1=param(b.b,a.a,a.b),lo=Math.max(0,Math.min(t0,t1)),hi=Math.min(1,Math.max(t0,t1));
				if(hi>=lo-eps){splits[i].push(lo,hi);for(const p of [a.a,a.b])if(on(p,b.a,b.b))splits[j].push(Math.min(1,Math.max(0,param(p,b.a,b.b))));if((hi-lo)*len(a.a,a.b)>eps&&key(a)!==key(b))partialOverlapPairs++}
			}
		}
		const points=[...ps.map(p=>({q:p.q,layers:p.layers})),...vias.map(v=>({q:v.c,layers}))];
		for(let i=0;i<tracks.length;i++)for(const p of points){const t=tracks[i];if(p.layers.includes(t.layer)&&on(p.q,t.a,t.b))splits[i].push(Math.min(1,Math.max(0,param(p.q,t.a,t.b))))}
		const g=new Map(),node=(p,l)=>l+":"+round(p[0])+","+round(p[1]);
		function edge(a,b,d,z){if(a===b)return;if(!g.has(a))g.set(a,[]);if(!g.has(b))g.set(b,[]);g.get(a).push([b,d,z]);g.get(b).push([a,d,z])}
		for(let i=0;i<tracks.length;i++){const t=tracks[i],s=[...new Set(splits[i])].sort((a,b)=>a-b);for(let j=1;j<s.length;j++){const a=at(t.a,t.b,s[j-1]),b=at(t.a,t.b,s[j]);if(len(a,b)>eps)edge(node(a,t.layer),node(b,t.layer),len(a,b),0)}}
		for(const p of points)for(let i=0;i<p.layers.length;i++)for(let j=0;j<i;j++)edge(node(p.q,p.layers[i]),node(p.q,p.layers[j]),0,1);
		function path(a,b,details=false){
			const start=a.layers.map(l=>node(a.q,l)),end=new Set(b.layers.map(l=>node(b.q,l))),best=new Map(),previous=new Map(),todo=[];
			for(const s of start){best.set(s,[0,0]);todo.push([s,0,0])}
			const decode=k=>{const [layer,xy]=k.split(":");return {layer,q:xy.split(",").map(Number)}};
			while(todo.length){todo.sort((a,b)=>b[1]-a[1]||b[2]-a[2]);const [u,d,z]=todo.pop(),old=best.get(u);if(d>old[0]+eps||Math.abs(d-old[0])<eps&&z>old[1])continue;
				if(end.has(u)){
					const result={mm:round(d),transitions:z,directMm:round(len(a.q,b.q)),detour:len(a.q,b.q)>eps?round(d/len(a.q,b.q)):null};
					if(details){
						const chain=[u];let k=u;while(previous.has(k)){k=previous.get(k);chain.push(k);if(chain.length>g.size+1)throw Error("path cycle")}
						chain.reverse();const p=chain.map(decode);result.segments=[];result.viaTransitions=[];
						for(let i=1;i<p.length;i++){
							const a=p[i-1],b=p[i];if(a.layer!==b.layer){result.viaTransitions.push({from:a.layer,to:b.layer,q:a.q});continue}
							if(len(a.q,b.q)>eps)result.segments.push({layer:a.layer,a:a.q,b:b.q});
						}
					}return result;
				}
				for(const [v,w,k] of g.get(u)||[]){const n=d+w,h=z+k,o=best.get(v);if(!o||n<o[0]-eps||Math.abs(n-o[0])<eps&&h<o[1]){best.set(v,[n,h]);if(details)previous.set(v,u);todo.push([v,n,h])}}
			}return null;
		}
		return {tracks,vias,ps,path,partialOverlapPairs};
	}
	// 長方形内の中心線長。部品下通過と保護領域の診断に用いる。
	function clipped(a,b,r){let lo=0,hi=1;for(let i=0;i<2;i++){const d=b[i]-a[i];if(Math.abs(d)<eps){if(a[i]<r[i]||a[i]>r[i+2])return 0;continue}const t0=(r[i]-a[i])/d,t1=(r[i+2]-a[i])/d;lo=Math.max(lo,Math.min(t0,t1));hi=Math.min(hi,Math.max(t0,t1));if(lo>=hi)return 0}return (hi-lo)*len(a,b)}
	const under=[],crystal=[];
	for(const c of M.components.filter(c=>c.body)){
		const own=new Set(c.pads.map(p=>p.net)),isCrystal=["X1","C22","C23","R14"].includes(c.ref);
		const r=c.body.slice();if(isCrystal){for(const p of c.pads){r[0]=Math.min(r[0],p.x-p.w/2);r[1]=Math.min(r[1],p.y-p.h/2);r[2]=Math.max(r[2],p.x+p.w/2);r[3]=Math.max(r[3],p.y+p.h/2)}r[0]-=.5;r[1]-=.5;r[2]+=.5;r[3]+=.5}
		for(const [i,t] of R.tracks.entries()){
			if(t.net!=="GND"&&!own.has(t.net)){const mm=clipped(local(c,t.a),local(c,t.b),c.body);if(mm>eps)under.push({ref:c.ref,net:t.net,layer:t.layer,index:i,mm:round(mm)})}
			if(isCrystal&&!["GND","XIN","XOUT","XTAL_OUT"].includes(t.net)){const w=t.width/2,bb=[r[0]-w,r[1]-w,r[2]+w,r[3]+w];if(clipped(local(c,t.a),local(c,t.b),bb)>eps)crystal.push({ref:c.ref,net:t.net,kind:"track",index:i})}
		}
		if(isCrystal)for(const [i,v] of R.vias.entries()){if(["GND","XIN","XOUT","XTAL_OUT"].includes(v.net))continue;const p=local(c,v.c),d=Math.hypot(Math.max(r[0]-p[0],p[0]-r[2],0),Math.max(r[1]-p[1],p[1]-r[3],0));if(d<v.size/2+eps)crystal.push({ref:c.ref,net:v.net,kind:"via",index:i})}
	}
	const graphs=new Map();
	for(const n of nets){const g=graphFor(n);graphs.set(n,g);let worst=null,unreachable=0;
		if(n!=="GND")for(let i=0;i<g.ps.length;i++)for(let j=0;j<i;j++){const p=g.path(g.ps[i],g.ps[j]);if(!p){unreachable++;continue}if(p.detour!==null&&(!worst||p.detour>worst.detour))worst={a:g.ps[i].tag,b:g.ps[j].tag,...p}}
		reports[n]={pads:g.ps.length,segments:g.tracks.length,vias:g.vias.length,lengthMm:round(g.tracks.reduce((s,t)=>s+len(t.a,t.b),0)),partialOverlapPairs:g.partialOverlapPairs,geometryGroups:(R.copperConnectionGroups||R.connectionGroups)[n]?.length??null,effectiveGroups:R.connectionGroups[n]?.length??null,centerlineUnreachablePairs:n==="GND"?null:unreachable,worstDetour:worst};
	}
	const input=R.usbPortReverse?["U5.6","U5.4"]:["U5.1","U5.3"],output=R.usbPortReverse?["U5.1","U5.3"]:["U5.6","U5.4"];
	const requested=[["J1.A6",input[0]],["J1.A7",input[1]],["J1.B6",input[0]],["J1.B7",input[1]],[output[0],"R3.1"],[output[1],"R4.1"],["R3.2","U1.52"],["R4.2","U1.51"],["J1.A5","R1.1"],["J1.B5","R2.1"],["D1.1","U4.1"],["U4.1","C1.1"],["U4.5","C2.1"],["U1.48","L1.2"],["U1.50","C5.1"],["U1.47","C5.2"],["U1.23","C18.1"]];
	for(const [a,b] of requested){const x=pads.find(p=>p.tag===a),y=pads.find(p=>p.tag===b);if(!x||!y||x.net!==y.net)throw Error(a+" "+b);paths[a+"→"+b]=graphs.get(x.net).path(x,y)}
	// 同方向・同層・中心線間隔0.2〜0.6mmの区間を投影し、重複を統合して並走長を算出する。
	// これは暫定の幾何学指標であり、差動インピーダンスや電気的結合を測定した値ではない。
	function parallelLength(a,b){
		let total=0;
		for(const x of a){
			const u=sub(x.b,x.a),l=len(x.a,x.b),e=u.map(v=>v/l),ranges=[];
			for(const y of b){
				if(x.layer!==y.layer)continue;
				const v=sub(y.b,y.a),m=len(y.a,y.b);
				if(m<eps||dot(e,v)/m<Math.cos(10*Math.PI/180))continue;
				const d0=sub(y.a,x.a),d1=sub(y.b,x.a),t0=dot(d0,e),t1=dot(d1,e),n0=cross(e,d0),n1=cross(e,d1);
				if(t1-t0<eps)continue;
				let lo=Math.max(0,t0),hi=Math.min(l,t1);if(hi<=lo)continue;
				// 投影座標上で符号付き法線距離を線形補間し、間隔帯との共通区間を取る。
				for(const [min,max] of [[.2,.6],[-.6,-.2]]){
					const slope=(n1-n0)/(t1-t0);
					let p=lo,q=hi;
					if(Math.abs(slope)<eps){if(n0<min-eps||n0>max+eps)continue}
					else{const t=t0+(min-n0)/slope,z=t0+(max-n0)/slope;p=Math.max(p,Math.min(t,z));q=Math.min(q,Math.max(t,z))}
					if(q>p)ranges.push([p,q]);
				}
			}
			ranges.sort((a,b)=>a[0]-b[0]);let lo=null,hi=null;
			for(const [p,q] of ranges){if(lo===null){lo=p;hi=q}else if(p<=hi+eps)hi=Math.max(hi,q);else{total+=hi-lo;lo=p;hi=q}}
			if(lo!==null)total+=hi-lo;
		}
		return round(total);
	}
	function pairDetail(i){
		const pp=requested.slice(i,i+2).map(([a,b])=>{const x=pads.find(p=>p.tag===a),y=pads.find(p=>p.tag===b);return graphs.get(x.net).path(x,y,true)});
		if(pp.some(p=>!p))return null;
		const [a,b]=pp,parallel=[parallelLength(a.segments,b.segments),parallelLength(b.segments,a.segments)];
		const sameTransitionOrder=a.viaTransitions.length===b.viaTransitions.length&&a.viaTransitions.every((v,i)=>v.from===b.viaTransitions[i].from&&v.to===b.viaTransitions[i].to);
		return {parallelMm:parallel,parallelFraction:parallel.map((v,i)=>pp[i].mm>eps?round(Math.min(1,v/pp[i].mm)):0),sameTransitionOrder,transitionDistancesMm:sameTransitionOrder?a.viaTransitions.map((v,i)=>round(len(v.q,b.viaTransitions[i].q))):null,transitionPoints:pp.map(p=>p.viaTransitions),centerlineSpacingBandMm:[.2,.6],maxAngleDifferenceDeg:10};
	}
	const pairs=[];for(let i=0;i<8;i+=2){const a=requested[i].join("→"),b=requested[i+1].join("→"),p=paths[a],q=paths[b];pairs.push({a,b,deltaMm:p&&q?round(Math.abs(p.mm-q.mm)):null,transitions:p&&q?[p.transitions,q.transitions]:null,reviewTargetMm:.5,impedanceVerified:false,geometry:pairDetail(i)})}
	// 未充填のIn1.Cu計画面に対する投影診断。実際の面連続性・インピーダンスは判定しない。
	function referencePlaneReview(){
		if(!Array.isArray(R.keepouts))return {available:false,verified:false,reason:"missing planned keepouts"};
		const clearance=.15,rect=(x0,y0,x1,y1)=>[[x0,y0],[x1,y0],[x1,y1],[x0,y1]],zones=[rect(.3,.3,M.width-.3,M.cut-.35),rect(.3,M.cut+.35,M.width-.3,M.length-.3)];
		const ground=R.vias.filter(v=>v.net==="GND"),pth=M.components.flatMap(c=>c.pads.filter(p=>p.drill&&p.net!=="GND").map(p=>({net:p.net,c:world(c,p.x,p.y),r:Math.hypot(p.w,p.h)/2+clearance,tag:c.ref+"."+p.n})));
		const holes=[...R.vias.filter(v=>v.net!=="GND").map((v,i)=>({net:v.net,c:v.c,r:v.size/2+clearance,tag:"via:"+i})),...pth];
		function polyInterval(a,b,poly){
			const v=sub(b,a),area=poly.reduce((s,p,i)=>s+cross(p,poly[(i+1)%poly.length]),0),sign=Math.sign(area);if(!sign)return null;
			let lo=0,hi=1;
			for(let i=0;i<poly.length;i++){
				const p=poly[i],e=sub(poly[(i+1)%poly.length],p),c=sign*cross(e,sub(a,p)),d=sign*cross(e,v);
				if(Math.abs(d)<eps){if(c<0)return null;continue}
				const t=-c/d;if(d>0)lo=Math.max(lo,t);else hi=Math.min(hi,t);
				if(hi<=lo)return null;
			}return [lo,hi];
		}
		function diskInterval(a,b,c,r){
			const v=sub(b,a),p=sub(a,c),A=dot(v,v),B=2*dot(v,p),C=dot(p,p)-r*r,D=B*B-4*A*C;
			if(A<eps*eps||D<=0)return null;
			const lo=Math.max(0,(-B-Math.sqrt(D))/(2*A)),hi=Math.min(1,(-B+Math.sqrt(D))/(2*A));return hi>lo?[lo,hi]:null;
		}
		function union(intervals){
			const ranges=intervals.filter(Boolean).sort((a,b)=>a[0]-b[0]),out=[];
			for(const q of ranges){const p=out.at(-1);if(p&&q[0]<=p[1]+eps)p[1]=Math.max(p[1],q[1]);else out.push(q.slice())}return out;
		}
		const measure=xs=>union(xs).reduce((s,[a,b])=>s+b-a,0);
		const nearest=q=>{let best=null;for(const v of ground){const d=len(q,v.c);if(!best||d<best.distanceMm)best={q:v.c,distanceMm:d}}return best?{q:best.q,distanceMm:round(best.distanceMm)}:null};
		const reports=requested.slice(0,8).map(([a,b])=>{
			const x=pads.find(p=>p.tag===a),y=pads.find(p=>p.tag===b),p=graphs.get(x.net).path(x,y,true);
			if(!p)return {a,b,net:x.net,connected:false};
			let outside=0,keepout=0,foreign=0,own=0;const keepoutTags=new Set(),foreignTags=new Set();
			for(const t of p.segments){
				const l=len(t.a,t.b),zi=zones.map(z=>polyInterval(t.a,t.b,z)),ki=R.keepouts.map(k=>({tag:k.tag,r:polyInterval(t.a,t.b,k.polygon)})),hi=holes.map(h=>({h,r:diskInterval(t.a,t.b,h.c,h.r)})).filter(h=>h.r);
				outside+=l*(1-measure(zi));keepout+=l*measure(ki.map(k=>k.r));
				// 対象ネット自身のアンチパッドと、他ネットのアンチパッドは別に記録する。
				const other=hi.filter(h=>h.h.net!==x.net),self=hi.filter(h=>h.h.net===x.net);
				foreign+=l*measure(other.map(h=>h.r));own+=l*measure(self.map(h=>h.r));
				for(const k of ki)if(k.r)keepoutTags.add(k.tag);
				for(const h of other)foreignTags.add(h.h.tag);
			}
			return {a,b,net:x.net,connected:true,lengthMm:p.mm,outsidePlannedZoneMm:round(outside),projectedKeepoutMm:round(keepout),foreignAntipadMm:round(foreign),ownAntipadMm:round(own),keepoutTags:[...keepoutTags],foreignAntipadCount:foreignTags.size,transitions:p.viaTransitions.map(v=>({...v,nearestGroundVia:nearest(v.q)}))};
		});
		const esdGround=pads.find(p=>p.tag==="U5.2");
		return {available:true,verified:false,zoneFilled:false,referenceLayer:"In1.Cu",zoneClearanceMm:clearance,pthAntipadModel:"conservative circumscribed disk",reports,esdGroundNearestVia:esdGround?nearest(esdGround.q):null,limitations:["unfilled planned zone only","centerline projection only; no copper connectivity or return-current simulation","own and foreign antipad lengths can overlap","thermal relief and actual stackup not modeled"]};
	}
	const referencePlane=referencePlaneReview();
	// コネクタ同一ネット端子間の距離と、部品内部を除いた端から端までの中心線長を別に測る。
	const connectorBranches=[["J1.A6","J1.B6"],["J1.A7","J1.B7"]].map(([a,b])=>{
		const x=pads.find(p=>p.tag===a),y=pads.find(p=>p.tag===b);
		return {a,b,path:x&&y&&x.net===y.net?graphs.get(x.net).path(x,y):null};
	});
	const usbEndToEnd=[0,2].map((start,i)=>{
		const lengths=[0,1].map(j=>{
			const keys=[start+j,4+j,6+j].map(k=>requested[k].join("→")),p=keys.map(k=>paths[k]);
			return p.every(Boolean)?{mm:round(p.reduce((s,q)=>s+q.mm,0)),transitions:p.reduce((s,q)=>s+q.transitions,0)}:null;
		});
		return {port:i===0?"A":"B",lengths,deltaMm:lengths.every(Boolean)?round(Math.abs(lengths[0].mm-lengths[1].mm)):null,internalComponentLengthExcluded:true};
	});
	return {schemaVersion:1,method:"centerline graph; vertical via length excluded; copper-edge-only contacts may be missed; no plane/impedance/EMC analysis",netCount:nets.length,exactDuplicates:duplicates.length,netReports:reports,paths,usbPairs:pairs,connectorBranches,usbEndToEnd,referencePlane,underComponents:under,crystalSignalIntrusions:crystal,formalDRC:false};
}
// 独立中心線監査に基づく暫定品質ゲート。規格適合や製造可否を保証しない。
function reviewUsbGeometry(M,R,limits={}){
	const maxDelta=limits.maxDeltaMm??.5,maxDetour=limits.maxDetour??2.5,maxTransitions=limits.maxTransitions??2,minParallel=limits.minParallelFraction??null,maxTransitionDistance=limits.maxTransitionDistanceMm??null;
	if(![maxDelta,maxDetour,maxTransitions].every(Number.isFinite)||maxDelta<0||maxDetour<1||maxTransitions<0)throw Error("invalid USB review limits");
	if(minParallel!==null&&(!Number.isFinite(minParallel)||minParallel<0||minParallel>1)||maxTransitionDistance!==null&&(!Number.isFinite(maxTransitionDistance)||maxTransitionDistance<0))throw Error("invalid pair geometry limits");
	const audit=auditRouting(M,R),pairs=audit.usbPairs.map(p=>{
		const a=audit.paths[p.a],b=audit.paths[p.b],reasons=[];
		if(!a||!b)reasons.push("missing-centerline-path");
		else{
			if(p.deltaMm>maxDelta)reasons.push("length-delta");
			if(a.detour>maxDetour||b.detour>maxDetour)reasons.push("detour");
			if(a.transitions!==b.transitions||a.transitions>maxTransitions||b.transitions>maxTransitions||!p.geometry?.sameTransitionOrder)reasons.push("layer-transitions");
			if(minParallel!==null&&p.geometry.parallelFraction.some(v=>v<minParallel))reasons.push("parallel-fraction");
			if(maxTransitionDistance!==null&&p.geometry.transitionDistancesMm?.some(v=>v>maxTransitionDistance))reasons.push("transition-separation");
		}
		return {...p,paths:[a,b],reasons,passed:reasons.length===0};
	});
	const unrelatedBodyHits=audit.underComponents.filter(x=>["USB_D_N","USB_D_P","USB_DP","USB_DM"].includes(x.net));
	return {limits:{maxDeltaMm:maxDelta,maxDetour,maxTransitions,minParallelFraction:minParallel,maxTransitionDistanceMm:maxTransitionDistance},pairs,geometryPassed:pairs.every(p=>p.passed),unrelatedBodyHits,impedanceVerified:false,returnPathVerified:false,accepted:false};
}
module.exports={auditRouting,reviewUsbGeometry};
if(require.main===module){
	const fs=require("node:fs"),path=require("node:path"),p=__dirname;
	const read=n=>JSON.parse(fs.readFileSync(path.join(p,n),"utf8"));
	const M=read(process.argv[2]||"pcb-14.8-rgb-model.json"),R=read(process.argv[3]||"pcb-14.8-rgb-routes.json");
	const output=JSON.stringify(auditRouting(M,R),null,"\t")+"\n";
	if(process.argv[4])fs.writeFileSync(path.join(p,process.argv[4]),output);else process.stdout.write(output);
}
