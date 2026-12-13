// 0116: 既存配置を維持したC18局所探索。暫定ランドでの比較のみ。
function searchC18(base,routeModel,limit=20){
	const M=JSON.parse(JSON.stringify(base)),c=M.components.find(c=>c.ref==="C18"),u=M.components.find(c=>c.ref==="U1");
	const orig=[c.x,c.y,c.a],rot=(x,y,a)=>{const t=-a*Math.PI/180;return [x*Math.cos(t)-y*Math.sin(t),x*Math.sin(t)+y*Math.cos(t)]};
	const pt=(c,x,y)=>{const p=rot(x,y,c.a);return [c.x+p[0],c.y+p[1]]};
	const poly=c=>[[c.area[0],c.area[1]],[c.area[2],c.area[1]],[c.area[2],c.area[3]],[c.area[0],c.area[3]]].map(p=>pt(c,...p));
	const overlap=(a,b)=>{for(const p of [a,b])for(let i=0;i<2;i++){const dx=p[i+1][0]-p[i][0],dy=p[i+1][1]-p[i][1],l=Math.hypot(dx,dy),pr=q=>q.map(v=>(v[0]*dy-v[1]*dx)/l),x=pr(a),y=pr(b);if(Math.max(...x)+.05<=Math.min(...y)||Math.max(...y)+.05<=Math.min(...x))return false}return true};
	const fixed=M.components.filter(p=>p.area&&p.ref!==c.ref).map(p=>poly(p));
	const pth=M.components.filter(c=>["J2","J3"].includes(c.ref)).flatMap(c=>c.pads.map(p=>({q:pt(c,p.x,p.y),r:p.w/2+.05})));
	const dest=pt(u,0,3.4375),candidates=[];
	for(let x=2.25;x<=7.75;x+=.25)for(let y=26;y<=35;y+=.25)for(const a of [0,45,90,135,180,225,270,315]){
		Object.assign(c,{x,y,a});const pp=poly(c);
		if(pp.some(p=>p[0]<.25||p[0]>M.width-.25||p[1]>M.cut-.5)||fixed.some(q=>overlap(pp,q))||pth.some(({q,r})=>{const [u,v]=rot(q[0]-x,q[1]-y,-a),b=c.area;return Math.hypot(Math.max(b[0]-u,u-b[2],0),Math.max(b[1]-v,v-b[3],0))<r}))continue;
		const p=pt(c,-.5,0);candidates.push({x,y,a,dist:Math.hypot(p[0]-dest[0],p[1]-dest[1])});
	}
	candidates.sort((a,b)=>a.dist-b.dist);
	const tried=[],best=[];
	for(const p of candidates.slice(0,limit)){
		Object.assign(c,{x:p.x,y:p.y,a:p.a});const q=routeModel(M,null,0,null,false,{protectCrystal:true,localOnly:true});
		const r={p,passed:q.localResults.filter(x=>x.ok).length,localResults:q.localResults};tried.push(r);
		if(r.passed===q.localResults.length){best.push({...r,model:JSON.parse(JSON.stringify(M)),route:q});break}
	}
	return {candidates:candidates.length,tried,best};
}
module.exports={searchC18};
if(require.main===module){
	const fs=require("node:fs"),path=require("node:path"),p=__dirname,{routeModel}=require("./route-rgb-draft.cjs");
	const M=JSON.parse(fs.readFileSync(path.join(p,"pcb-14.8-rgb-model.json"),"utf8"));
	fs.writeFileSync(path.join(p,"0116-007-c18-local-study.json"),JSON.stringify(searchC18(M,routeModel))+"\n");
}
