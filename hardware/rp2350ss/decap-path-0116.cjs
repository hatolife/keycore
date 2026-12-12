// 0116: 配線グラフ上で、指定した電源ピンから同じネットのコンデンサのパッドまでの最短経路長を求める。使い方: node decap-path-0116.cjs 出力ディレクトリの絶対パス U1.1 U1.23 ...
const d=process.argv[2],M=require(d+"/pcb-14.8-rgb-model.json"),R=require(d+"/pcb-14.8-rgb-routes.json");
const rot=(x,y,a)=>{const t=-a*Math.PI/180;return [x*Math.cos(t)-y*Math.sin(t),x*Math.sin(t)+y*Math.cos(t)]};
const pads=[];for(const c of M.components)for(const p of c.pads){const v=rot(p.x,p.y,c.a),t=-c.a*Math.PI/180,hx=(Math.abs(Math.cos(t))*p.w+Math.abs(Math.sin(t))*p.h)/2,hy=(Math.abs(Math.sin(t))*p.w+Math.abs(Math.cos(t))*p.h)/2;pads.push({id:c.ref+"."+p.n,net:p.net,x:c.x+v[0],y:c.y+v[1],hx,hy})}
const key=(p,l)=>l+":"+p[0].toFixed(3)+","+p[1].toFixed(3);
const G={};const add=(a,b,w)=>{(G[a]=G[a]||[]).push([b,w]);(G[b]=G[b]||[]).push([a,w])};
const inPad=(p,q)=>Math.abs(p[0]-q.x)<=q.hx+1e-6&&Math.abs(p[1]-q.y)<=q.hy+1e-6;
for(const t of R.tracks){const L=t.layer[0],a=key(t.a,L),b=key(t.b,L);add(a,b,Math.hypot(t.b[0]-t.a[0],t.b[1]-t.a[1]));
	for(const e of [t.a,t.b]){for(const q of pads)if(q.net===t.net&&L==="F"&&inPad(e,q))add(key(e,L),"pad:"+q.id,Math.hypot(e[0]-q.x,e[1]-q.y))}}
// 線の途中に接する端点（T字）をつなぐ。
const pts={};for(const t of R.tracks){const L=t.layer[0];for(const e of [t.a,t.b])(pts[L]=pts[L]||[]).push([e,t.net])}
for(const t of R.tracks){const L=t.layer[0];for(const [e,n] of pts[L]){if(n!==t.net)continue;const dx=t.b[0]-t.a[0],dy=t.b[1]-t.a[1],l2=dx*dx+dy*dy;if(!l2)continue;const u=((e[0]-t.a[0])*dx+(e[1]-t.a[1])*dy)/l2;if(u<=1e-6||u>=1-1e-6)continue;const px=t.a[0]+u*dx,py=t.a[1]+u*dy;if(Math.hypot(px-e[0],py-e[1])<1e-4){add(key(e,L),key(t.a,L),u*Math.sqrt(l2));add(key(e,L),key(t.b,L),(1-u)*Math.sqrt(l2))}}}
// 線が途中でパッドを通る場合は、パッド中心に最も近い点で分割してつなぐ。
for(const t of R.tracks){if(t.layer[0]!=="F")continue;const dx=t.b[0]-t.a[0],dy=t.b[1]-t.a[1],l2=dx*dx+dy*dy;if(!l2)continue;for(const q of pads){if(q.net!==t.net)continue;const u=Math.max(0,Math.min(1,((q.x-t.a[0])*dx+(q.y-t.a[1])*dy)/l2)),pp=[t.a[0]+u*dx,t.a[1]+u*dy];if(u>1e-6&&u<1-1e-6&&inPad(pp,q)){const k="mid:"+q.id+":"+t.a+t.b;add(k,key(t.a,"F"),u*Math.sqrt(l2));add(k,key(t.b,"F"),(1-u)*Math.sqrt(l2));add(k,"pad:"+q.id,Math.hypot(pp[0]-q.x,pp[1]-q.y))}}}
for(const v of R.vias)add(key(v.c,"F"),key(v.c,"B"),0);
const dij=s=>{const D={[s]:0},Q=[[0,s]];while(Q.length){Q.sort((a,b)=>a[0]-b[0]);const [w,u]=Q.shift();if(w>D[u])continue;for(const [v,c] of G[u]||[]){const n=w+c;if(D[v]===undefined||n<D[v]){D[v]=n;Q.push([n,v])}}}return D};
const caps=pads.filter(p=>/^C\d/.test(p.id));
// 「A:B」の形で渡すと、パッドAからパッドBまでの最短経路長を出す（USBの等長確認などに使う）。
for(const pp of process.argv.slice(3).filter(x=>x.includes(":"))){const [a,b]=pp.split(":");const D=dij("pad:"+a);const l=D["pad:"+b];console.log(a+"→"+b,l===undefined?"未接続":l.toFixed(2))}
for(const pid of process.argv.slice(3).filter(x=>!x.includes(":"))){const p=pads.find(q=>q.id===pid);const D=dij("pad:"+pid);const r=caps.filter(c=>c.net===p.net&&D["pad:"+c.id]!==undefined).map(c=>[c.id,D["pad:"+c.id]]).sort((a,b)=>a[1]-b[1]).slice(0,2);
	console.log(pid,p.net,r.map(([c,l])=>c+" "+l.toFixed(2)).join(" / "))}
