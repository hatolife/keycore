// 0116: 成立済み13経路を維持し、最後の発振経路を局所的に探索する。
function refineClock(base,study,routeModel,limit=12){
	const M=JSON.parse(JSON.stringify(base)),by=Object.fromEntries(M.components.map(c=>[c.ref,c])),u=by.U1;
	const rot=(x,y,a)=>{const t=-a*Math.PI/180;return [x*Math.cos(t)-y*Math.sin(t),x*Math.sin(t)+y*Math.cos(t)]};
	const pt=(c,x,y)=>{const p=rot(x,y,c.a);return [c.x+p[0],c.y+p[1]]};
	const poly=c=>[[c.area[0],c.area[1]],[c.area[2],c.area[1]],[c.area[2],c.area[3]],[c.area[0],c.area[3]]].map(p=>pt(c,...p));
	const overlap=(a,b)=>{for(const p of [a,b])for(let i=0;i<2;i++){const dx=p[i+1][0]-p[i][0],dy=p[i+1][1]-p[i][1],l=Math.hypot(dx,dy),pr=q=>q.map(v=>(v[0]*dy-v[1]*dx)/l),x=pr(a),y=pr(b);if(Math.max(...x)+.05<=Math.min(...y)||Math.max(...y)+.05<=Math.min(...x))return false}return true};
	const pth=M.components.filter(c=>["J2","J3"].includes(c.ref)).flatMap(c=>c.pads.map(p=>({q:pt(c,p.x,p.y),r:p.w/2+.05})));
	const dist=(a,b)=>Math.hypot(a[0]-b[0],a[1]-b[1]),pad=(c,n)=>{const p=c.pads.find(p=>p.n===n);return pt(c,p.x,p.y)};
	const set=(c,v)=>Object.assign(c,{x:v[0],y:v[1],a:v[2]});
	const tried=[],best=[];
	for(const [i,b] of study.tried.entries()){
		if(b.passed!==13)continue;
		for(const [r,v] of Object.entries(b.positions))set(by[r],v);
		const fail=b.localResults.find(q=>!q.ok),ref=fail.net==="XOUT"?"R14":"X1",c=by[ref],old=[c.x,c.y,c.a],fixed=M.components.filter(p=>p.area&&p.ref!==ref).map(poly);
		const sites=[];
		for(let x=Math.max(2.25,old[0]-2.5);x<=old[0]+2.5;x+=.125)for(let y=Math.max(26,old[1]-2.5);y<=Math.min(37,old[1]+2.5);y+=.125)for(const a of [old[2],0,45,90,135,180,225,270,315].filter((a,i,l)=>l.indexOf(a)===i)){
			const v=[x,y,a];set(c,v);const pp=poly(c);
			if(pp.some(q=>q[0]<.25||q[0]>M.width-.25||q[1]>M.cut-.5)||fixed.some(q=>overlap(pp,q))||pth.some(({q,r})=>{const [x,y]=rot(q[0]-c.x,q[1]-c.y,-c.a),b=c.area;return Math.hypot(Math.max(b[0]-x,x-b[2],0),Math.max(b[1]-y,y-b[3],0))<r}))continue;
			const cost=ref==="R14"?2*dist(pad(c,"1"),pad(u,"22"))+dist(pad(c,"2"),pad(by.X1,"3")):2*dist(pad(c,"1"),pad(u,"21"))+dist(pad(c,"1"),pad(by.C22,"1"))+dist(pad(c,"3"),pad(by.R14,"2"))+dist(pad(c,"3"),pad(by.C23,"1"));
			sites.push({v,cost});
		}
		sites.sort((a,b)=>a.cost-b.cost);
		for(const q of sites.slice(0,limit)){
			set(c,q.v);
			const route=routeModel(M,null,0,null,false,{protectCrystal:true,localOnly:true,wideEndpoints:true}),passed=route.localResults.filter(x=>x.ok).length;
			const r={baseIndex:i,ref,pos:q.v,passed,localResults:route.localResults};tried.push(r);
			if(passed===route.localResults.length){best.push({...r,model:JSON.parse(JSON.stringify(M)),route});return {tried,best}}
		}
	}
	return {tried,best};
}
module.exports={refineClock};
if(require.main===module){
	const fs=require("node:fs"),path=require("node:path"),p=__dirname,{routeModel}=require("./route-rgb-draft.cjs");
	const read=n=>JSON.parse(fs.readFileSync(path.join(p,n),"utf8"));
	fs.writeFileSync(path.join(p,"0116-017-clock-refine-study.json"),JSON.stringify(refineClock(read("pcb-14.8-rgb-model.json"),read("0116-014-clock-cluster-study.json"),routeModel))+"\n");
}
