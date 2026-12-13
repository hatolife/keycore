// 0116: L1推奨ランドと発振成立候補に対しC4の局所配線を探索する。
function refineC4(study,clockOrder,routeModel,limit=20){
	const rot=(x,y,a)=>{const t=-a*Math.PI/180;return [x*Math.cos(t)-y*Math.sin(t),x*Math.sin(t)+y*Math.cos(t)]};
	const pt=(c,x,y)=>{const p=rot(x,y,c.a);return [c.x+p[0],c.y+p[1]]};
	const poly=c=>[[c.area[0],c.area[1]],[c.area[2],c.area[1]],[c.area[2],c.area[3]],[c.area[0],c.area[3]]].map(p=>pt(c,...p));
	const overlap=(a,b)=>{for(const p of [a,b])for(let i=0;i<2;i++){const dx=p[i+1][0]-p[i][0],dy=p[i+1][1]-p[i][1],l=Math.hypot(dx,dy),pr=q=>q.map(v=>(v[0]*dy-v[1]*dx)/l),x=pr(a),y=pr(b);if(Math.max(...x)+.05<=Math.min(...y)||Math.max(...y)+.05<=Math.min(...x))return false}return true};
	const dist=(a,b)=>Math.hypot(a[0]-b[0],a[1]-b[1]),pad=(c,n)=>{const p=c.pads.find(p=>p.n===n);return pt(c,p.x,p.y)};
	const tried=[],best=[];
	for(const [i,b] of study.best.entries()){
		const M=JSON.parse(JSON.stringify(b.model)),c=M.components.find(c=>c.ref==="C4"),u=M.components.find(c=>c.ref==="U1");
		const fixed=M.components.filter(p=>p.area&&p.ref!=="C4").map(poly),pth=M.components.filter(c=>["J2","J3"].includes(c.ref)).flatMap(c=>c.pads.map(p=>({q:pt(c,p.x,p.y),r:p.w/2+.05}))),sites=[];
		for(let x=8;x<=13.75;x+=.125)for(let y=18;y<=26;y+=.125)for(const a of [0,45,90,135,180,225,270,315]){
			Object.assign(c,{x,y,a});const pp=poly(c);
			if(pp.some(q=>q[0]<.25||q[0]>M.width-.25||q[1]>M.cut-.5)||fixed.some(q=>overlap(pp,q))||pth.some(({q,r})=>{const [u,v]=rot(q[0]-x,q[1]-y,-a),b=c.area;return Math.hypot(Math.max(b[0]-u,u-b[2],0),Math.max(b[1]-v,v-b[3],0))<r}))continue;
			sites.push({x,y,a,cost:dist(pad(c,"1"),pad(u,"49"))+dist(pad(c,"2"),pad(u,"47"))});
		}
		sites.sort((a,b)=>a.cost-b.cost);
		for(const p of sites.slice(0,limit)){
			Object.assign(c,{x:p.x,y:p.y,a:p.a});
			const r=routeModel(M,null,0,null,false,{protectCrystal:true,localOnly:true,wideEndpoints:true,clockLocalOrder:clockOrder,buckLocalOrder:[0,1,2,3,4,5,6]});
			const q={i,p,passed:r.localResults.filter(x=>x.ok).length,failed:r.localResults.filter(x=>!x.ok).map(x=>x.a+"-"+x.b)};tried.push(q);
			if(q.passed===14){best.push({...q,model:JSON.parse(JSON.stringify(M)),route:r,clockOrder,buckOrder:[0,1,2,3,4,5,6]});return {tried,best}}
		}
	}
	return {tried,best};
}
module.exports={refineC4};
if(require.main===module){
	const fs=require("node:fs"),path=require("node:path"),p=__dirname,{routeModel}=require("./route-rgb-draft.cjs");
	const read=n=>JSON.parse(fs.readFileSync(path.join(p,n),"utf8"));
	fs.writeFileSync(path.join(p,"0116-009-c4-refine-study.json"),JSON.stringify(refineC4(read("0116-013-clock-buck-combined-study.json"),read("0116-016-clock-priority-candidate.json").order,routeModel))+"\n");
}
