// 0116: USB抵抗と周囲の小部品を一体で配置する。暫定ランドでの探索。
function studyUsbCluster(base,routeModel,width,limit=8,mcOrder=false){
	const M=JSON.parse(JSON.stringify(base.model)),dx=width-M.width;M.width=width;
	for(const c of M.components){if(c.ref==="J3")c.x+=dx;else if(c.ref!=="J2")c.x+=dx/2}
	const by=Object.fromEntries(M.components.map(c=>[c.ref,c])),movable=["R3","R4","C14","C15","C12","R6","C17","C5"],orig=Object.fromEntries(movable.map(r=>[r,[by[r].x,by[r].y,by[r].a]]));
	const rot=(x,y,a)=>{const t=-a*Math.PI/180;return [x*Math.cos(t)-y*Math.sin(t),x*Math.sin(t)+y*Math.cos(t)]};
	const pt=(c,x,y)=>{const p=rot(x,y,c.a);return [c.x+p[0],c.y+p[1]]},pad=(c,n)=>{const p=c.pads.find(p=>p.n===n);return pt(c,p.x,p.y)};
	const poly=c=>[[c.area[0],c.area[1]],[c.area[2],c.area[1]],[c.area[2],c.area[3]],[c.area[0],c.area[3]]].map(p=>pt(c,...p));
	const overlap=(a,b)=>{for(const p of [a,b])for(let i=0;i<2;i++){const dx=p[i+1][0]-p[i][0],dy=p[i+1][1]-p[i][1],l=Math.hypot(dx,dy),pr=q=>q.map(v=>(v[0]*dy-v[1]*dx)/l),x=pr(a),y=pr(b);if(Math.max(...x)+.05<=Math.min(...y)||Math.max(...y)+.05<=Math.min(...x))return false}return true};
	const dist=(a,b)=>Math.hypot(a[0]-b[0],a[1]-b[1]),set=(c,v)=>Object.assign(c,{x:v[0],y:v[1],a:v[2]});
	const fixed=M.components.filter(c=>c.area&&!movable.includes(c.ref)).map(poly),pth=M.components.filter(c=>["J2","J3"].includes(c.ref)).flatMap(c=>c.pads.map(p=>({q:pt(c,p.x,p.y),r:p.w/2+.05})));
	function fits(c,occ){const p=poly(c);return p.every(q=>q[0]>=.25&&q[0]<=M.width-.25&&q[1]>=.25&&q[1]<=M.cut-.5)&&!occ.some(q=>overlap(p,q))&&!pth.some(({q,r})=>{const [x,y]=rot(q[0]-c.x,q[1]-c.y,-c.a),b=c.area;return Math.hypot(Math.max(b[0]-x,x-b[2],0),Math.max(b[1]-y,y-b[3],0))<r})}
	const candidates=[];
	for(let x=9.5;x<=width-2.25;x+=.125)for(let y=14.5;y<=22.5;y+=.125)for(const a of [90,270,225,315])for(const gap of [.875,1,1.125,1.25,1.5,1.875])for(const sign of [-1,1]){
		const delta=rot(0,sign*gap,a),p=[x,y,a],n=[x+delta[0],y+delta[1],a];
		if(mcOrder&&n[0]<=p[0]+.5)continue;
		set(by.R3,p);set(by.R4,n);if(!fits(by.R3,fixed)||!fits(by.R4,[...fixed,poly(by.R3)]))continue;
		const ls=[dist(pad(by.R3,"1"),pad(by.U5,"6")),dist(pad(by.R4,"1"),pad(by.U5,"4")),dist(pad(by.R3,"2"),pad(by.U1,"52")),dist(pad(by.R4,"2"),pad(by.U1,"51"))];
		const cost=ls[0]+ls[1]+2*(ls[2]+ls[3])+3*(Math.abs(ls[0]-ls[1])+Math.abs(ls[2]-ls[3]))+gap;
		candidates.push({p,n,cost});
	}
	candidates.sort((a,b)=>a.cost-b.cost);
	const tried=[],best=[],used=new Set();
	for(const item of candidates){
		const id=item.p.map(v=>Math.round(v*4)/4).join()+":"+item.n.map(v=>Math.round(v*4)/4).join();
		if(used.has(id))continue;used.add(id);
		for(const r of movable)set(by[r],orig[r]);set(by.R3,item.p);set(by.R4,item.n);
		const occ=[...fixed,poly(by.R3),poly(by.R4)],moved=[];let fail=null;
		for(const ref of ["C5","C17","R6","C12","C14","C15"]){
			const c=by[ref],o=orig[ref];if(fits(c,occ)){occ.push(poly(c));continue}
			let best=null;
			for(let x=Math.max(.75,o[0]-4);x<=Math.min(width-.75,o[0]+4);x+=.25)for(let y=Math.max(9,o[1]-4);y<=o[1]+4;y+=.25)for(const a of [...new Set([o[2],0,90,180,270,45,315])]){
				const v=[x,y,a];set(c,v);
				const cost=dist(v,o)+(a===o[2]?0:.1)+(ref==="C5"?dist(pad(c,"1"),pad(by.L1,"1"))+dist(pad(c,"1"),pad(by.U1,"50")):ref==="C17"?dist(pad(c,"1"),pad(by.U2,"8")):0);
				if(best&&cost>=best.cost)continue;if(fits(c,occ))best={v,cost};
			}
			if(!best){fail=ref;break}set(c,best.v);occ.push(poly(c));moved.push(ref);
		}
		if(fail){tried.push({item,fail,moved});if(tried.length>=limit)break;continue}
		const options={...base.options,localOnly:true,coupledTopTags:["U5.6","J1.A6","J1.B6"],coupledFallback:true,coupledFanoutReach:2.5,coupledMinParallel:.3,...(mcOrder?{coupledTopTags:[],coupledInnerTags:["R3.2"],coupledBentFanout:true,coupledOffsets:[[6,0],[6,2],[6,-2]]}: {})};
		const R=routeModel(M,null,0,null,false,options),local=R.localResults.filter(x=>x.ok).length,power=R.powerLinks.every(x=>x.ok),pairs=R.reservedPairs.map(x=>({ok:x.ok,delta:x.lengthDelta,method:x.method,parallel:x.parallelLength}));
		const good=local===14&&power&&pairs.every(x=>x.ok),q={item,moved,local,power,pairs,positions:Object.fromEntries(movable.map(r=>[r,[by[r].x,by[r].y,by[r].a]])),good};tried.push(q);
		if(good)best.push({...q,model:JSON.parse(JSON.stringify(M)),options,score:Math.max(...pairs.map(x=>x.delta))});
		if(tried.length>=limit)break;
	}
	best.sort((a,b)=>a.score-b.score);return {width,mcOrder,candidates:candidates.length,tried,best:best.slice(0,2)};
}
module.exports={studyUsbCluster};
if(require.main===module){
	const fs=require("node:fs"),path=require("node:path"),d=__dirname,{routeModel}=require("./route-rgb-draft.cjs");
	const width=Number(process.argv[2]||14.8),C=JSON.parse(fs.readFileSync(path.join(d,"0116-050-usb-geometry-gate-trial.json"),"utf8"));
	fs.writeFileSync(path.join(d,"0116-069-usb-cluster-"+width+(process.argv.includes("--mcu-order")?"-mcu-order":"")+".json"),JSON.stringify(studyUsbCluster(C,routeModel,width,8,process.argv.includes("--mcu-order")))+"\n");
}
