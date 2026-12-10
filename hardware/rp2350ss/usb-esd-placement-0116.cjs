// 0116: ESD保護素子U5と局所電源C3の近接配置を比較する。全体・正式品質は別判定。
function searchEsd(base,routeModel,limit=12){
	const M=JSON.parse(JSON.stringify(base.model)),by=Object.fromEntries(M.components.map(c=>[c.ref,c]));
	const rot=(x,y,a)=>{const t=-a*Math.PI/180;return [x*Math.cos(t)-y*Math.sin(t),x*Math.sin(t)+y*Math.cos(t)]};
	const pt=(c,x,y)=>{const p=rot(x,y,c.a);return [c.x+p[0],c.y+p[1]]};
	const poly=c=>[[c.area[0],c.area[1]],[c.area[2],c.area[1]],[c.area[2],c.area[3]],[c.area[0],c.area[3]]].map(p=>pt(c,...p));
	const overlap=(a,b)=>{for(const p of [a,b])for(let i=0;i<2;i++){const dx=p[i+1][0]-p[i][0],dy=p[i+1][1]-p[i][1],l=Math.hypot(dx,dy),pr=q=>q.map(v=>(v[0]*dy-v[1]*dx)/l),x=pr(a),y=pr(b);if(Math.max(...x)+.05<=Math.min(...y)||Math.max(...y)+.05<=Math.min(...x))return false}return true};
	const dist=(a,b)=>Math.hypot(a[0]-b[0],a[1]-b[1]),pad=(c,n)=>{const p=c.pads.find(p=>p.n===n);return pt(c,p.x,p.y)};
	const fixed=M.components.filter(p=>p.area&&!["U5","C3"].includes(p.ref)).map(poly),pth=M.components.filter(c=>["J2","J3"].includes(c.ref)).flatMap(c=>c.pads.map(p=>({q:pt(c,p.x,p.y),r:p.w/2+.05})));
	const set=(c,p)=>Object.assign(c,{x:p.x,y:p.y,a:p.a});
	function fits(c,occ){const p=poly(c);return p.every(q=>q[0]>=.25&&q[0]<=M.width-.25&&q[1]>=.25&&q[1]<=M.cut-.5)&&!occ.some(q=>overlap(p,q))&&!pth.some(({q,r})=>{const [x,y]=rot(q[0]-c.x,q[1]-c.y,-c.a),b=c.area;return Math.hypot(Math.max(b[0]-x,x-b[2],0),Math.max(b[1]-y,y-b[3],0))<r})}
	const u=by.U5,c=by.C3,orig={x:c.x,y:c.y,a:c.a},sites=[];
	for(let x=5.5;x<=9;x+=.125)for(let y=9.75;y<=12.25;y+=.125)for(const a of [270,90,225,315]){
		set(u,{x,y,a});if(!fits(u,fixed))continue;
		const pairs=base.options.reserveUsbPairs.filter(p=>p.some(q=>q.some(tag=>tag.startsWith("U5."))));
		const lengths=pairs.map(p=>p.map(([a,b])=>{const [ar,an]=a.split("."),[br,bn]=b.split(".");return dist(pad(by[ar],an),pad(by[br],bn))}));
		let score=lengths.reduce((s,p)=>s+p[0]+p[1]+3*Math.abs(p[0]-p[1]),0);
		const occ=[...fixed,poly(u)];let cs=[];
		for(let xx=3.25;xx<=8;xx+=.25)for(let yy=9.25;yy<=13;yy+=.25)for(const aa of [0,90,180,270]){
			set(c,{x:xx,y:yy,a:aa});if(!fits(c,occ))continue;cs.push({x:xx,y:yy,a:aa,cost:dist(pad(u,"5"),pad(c,"1"))+.4*dist([xx,yy],[orig.x,orig.y])});
		}
		cs.sort((a,b)=>a.cost-b.cost);for(const p of cs.slice(0,2))sites.push({u:{x,y,a},c:{x:p.x,y:p.y,a:p.a},score:score+p.cost});
	}
	sites.sort((a,b)=>a.score-b.score);const tried=[],best=[];
	for(const p of sites.slice(0,limit)){
		set(u,p.u);set(c,p.c);
		const r=routeModel(M,null,0,null,false,{...base.options,localOnly:true});
		const good=r.localResults.every(x=>x.ok)&&r.powerLinks.every(x=>x.ok)&&r.reservedPairs.every(x=>x.ok),delta=r.reservedPairs.map(x=>x.lengthDelta),length=r.reservedPairs.reduce((s,x)=>s+x.results.reduce((t,y)=>t+y.length,0),0);
		const q={p,good,delta,length,local:r.localResults.filter(x=>x.ok).length,power:r.powerLinks.map(x=>[x.a,x.ok]),score:good?Math.max(...delta)+.05*length:null};tried.push(q);
		if(good)best.push({...q,model:JSON.parse(JSON.stringify(M)),route:r});
	}
	best.sort((a,b)=>a.score-b.score);return {sites:sites.length,tried,best:best.slice(0,2)};
}
module.exports={searchEsd};
if(require.main===module){
	const fs=require("node:fs"),path=require("node:path"),p=__dirname,{routeModel}=require("./route-rgb-draft.cjs");
	const C=JSON.parse(fs.readFileSync(path.join(p,"0116-050-usb-geometry-gate-trial.json"),"utf8"));
	fs.writeFileSync(path.join(p,"0116-046-usb-esd-placement-study.json"),JSON.stringify(searchEsd(C,routeModel,8))+"\n");
}
