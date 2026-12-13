// 0116 step43: 手配線の幾何学的な接続検査。パッド（F.Cu）・配線端点・viaの接触からネットごとの連結成分を求める。
// con()の宣言を信用せず、実際の形状で未接続を検出するために使う。
const rot=(x,y,a)=>{const t=-a*Math.PI/180;return [x*Math.cos(t)-y*Math.sin(t),x*Math.sin(t)+y*Math.cos(t)]};
// 点が回転矩形パッドの内側にあるか判定する。
function inPad(c,p,pt,eps=1e-3){const v=rot(pt[0]-c.x,pt[1]-c.y,-c.a);return Math.abs(v[0]-p.x)<=p.w/2+eps&&Math.abs(v[1]-p.y)<=p.h/2+eps}
// 点と線分の距離を求める。
function segDist(p,a,b){const dx=b[0]-a[0],dy=b[1]-a[1],l=dx*dx+dy*dy;let t=l?((p[0]-a[0])*dx+(p[1]-a[1])*dy)/l:0;t=Math.max(0,Math.min(1,t));return Math.hypot(p[0]-a[0]-t*dx,p[1]-a[1]-t*dy)}
function check(model,tracks,vias,links=[]){
	const nodes=[],par=[];const add=(net,o)=>{par.push(nodes.length);nodes.push({net,...o});return nodes.length-1};
	const find=i=>{while(par[i]!==i){par[i]=par[par[i]];i=par[i]}return i},uni=(a,b)=>{par[find(a)]=find(b)};
	for(const c of model.components)for(const p of c.pads||[])if(p.net&&p.net!=="NC"&&p.net!=="GND")add(p.net,{kind:"pad",tag:c.ref+"."+p.n,c,p});
	for(const t of tracks)add(t.net,{kind:"track",t});for(const v of vias)add(v.net,{kind:"via",v});
	const by={};nodes.forEach((n,i)=>(by[n.net]=by[n.net]||[]).push(i));
	for(const [net,ids] of Object.entries(by)){
		const P=ids.filter(i=>nodes[i].kind==="pad"),T=ids.filter(i=>nodes[i].kind==="track"),Vv=ids.filter(i=>nodes[i].kind==="via");
		for(const i of T){const t=nodes[i].t;for(const e of [t.a,t.b]){
			const th=j=>nodes[j].p.type&&nodes[j].p.type!=="smd";	// 貫通穴のパッドは全層でつながる。
			for(const j of P)if((t.layer==="F.Cu"||th(j))&&inPad(nodes[j].c,nodes[j].p,e))uni(i,j);
			for(const j of P){if(t.layer!=="F.Cu"&&!th(j))continue;const c=nodes[j].c,p=nodes[j].p,v=rot(p.x,p.y,c.a);if(segDist([c.x+v[0],c.y+v[1]],t.a,t.b)<=Math.min(p.w,p.h)/2)uni(i,j)}	// パッド上を通過する配線。
			for(const j of Vv)if(Math.hypot(e[0]-nodes[j].v.c[0],e[1]-nodes[j].v.c[1])<=nodes[j].v.size/2+1e-3)uni(i,j);
			for(const j of T)if(j!==i&&nodes[j].t.layer===t.layer&&segDist(e,nodes[j].t.a,nodes[j].t.b)<=nodes[j].t.width/2+1e-3)uni(i,j);}}
	}
	const tagId=Object.fromEntries(nodes.map((n,i)=>[n.tag,i]).filter(x=>x[0]));for(const [a,b] of links)if(a in tagId&&b in tagId)uni(tagId[a],tagId[b]);	// 部品内部の接続（U5のTVS等）。
	const res={},all={};for(const [net,ids] of Object.entries(by)){const P=ids.filter(i=>nodes[i].kind==="pad");if(P.length<2)continue;const g={};for(const i of P)(g[find(i)]=g[find(i)]||[]).push(nodes[i].tag);
		const dang=ids.filter(i=>nodes[i].kind!=="pad"&&!P.some(j=>find(j)===find(i))).length;
		all[net]=Object.values(g);if(Object.keys(g).length>1||dang)res[net]={groups:Object.values(g),dangling:dang}}
	return {bad:res,groups:all};
}
module.exports={check};
