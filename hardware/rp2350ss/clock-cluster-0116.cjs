// 0116: C18通路を先に予約し、発振回路と干渉する小部品を再配置する。
function searchClock(base,routeModel,limit=12){
	const M=JSON.parse(JSON.stringify(base)),by=Object.fromEntries(M.components.map(c=>[c.ref,c])),u=by.U1;
	const moving=["C18","X1","R14","C22","C23","C10","C11","C19","R15"];
	const orig=Object.fromEntries(moving.map(r=>[r,[by[r].x,by[r].y,by[r].a]]));
	const rot=(x,y,a)=>{const t=-a*Math.PI/180;return [x*Math.cos(t)-y*Math.sin(t),x*Math.sin(t)+y*Math.cos(t)]};
	const pt=(c,x,y)=>{const p=rot(x,y,c.a);return [c.x+p[0],c.y+p[1]]};
	const poly=(c,b=c.area)=>[[b[0],b[1]],[b[2],b[1]],[b[2],b[3]],[b[0],b[3]]].map(p=>pt(c,...p));
	const overlap=(a,b)=>{for(const p of [a,b])for(let i=0;i<2;i++){const dx=p[i+1][0]-p[i][0],dy=p[i+1][1]-p[i][1],l=Math.hypot(dx,dy),pr=q=>q.map(v=>(v[0]*dy-v[1]*dx)/l),x=pr(a),y=pr(b);if(Math.max(...x)+.05<=Math.min(...y)||Math.max(...y)+.05<=Math.min(...x))return false}return true};
	const fixed=M.components.filter(c=>c.area&&!moving.includes(c.ref)).map(c=>poly(c));
	const pth=M.components.filter(c=>["J2","J3"].includes(c.ref)).flatMap(c=>c.pads.map(p=>({q:pt(c,p.x,p.y),r:p.w/2+.05})));
	const dist=(a,b)=>Math.hypot(a[0]-b[0],a[1]-b[1]),pad=(c,n)=>{const p=c.pads.find(p=>p.n===n);return pt(c,p.x,p.y)};
	const set=(c,v)=>Object.assign(c,{x:v[0],y:v[1],a:v[2]});
	function fits(c,occ){const p=poly(c);return p.every(q=>q[0]>=.25&&q[0]<=M.width-.25&&q[1]>=.25&&q[1]<=M.cut-.5)&&!occ.some(q=>overlap(p,q))&&!pth.some(({q,r})=>{const [x,y]=rot(q[0]-c.x,q[1]-c.y,-c.a),b=c.area;return Math.hypot(Math.max(b[0]-x,x-b[2],0),Math.max(b[1]-y,y-b[3],0))<r})}
	function corridorClear(c){
		const b=c.body.slice();for(const p of c.pads){b[0]=Math.min(b[0],p.x-p.w/2);b[1]=Math.min(b[1],p.y-p.h/2);b[2]=Math.max(b[2],p.x+p.w/2);b[3]=Math.max(b[3],p.y+p.h/2)}
		const r=[b[0]-.65,b[1]-.65,b[2]+.65,b[3]+.65],a=pad(u,"23"),z=pad(by.C18,"1");
		return !Array.from({length:25},(_,i)=>[a[0]+(z[0]-a[0])*i/24,a[1]+(z[1]-a[1])*i/24]).some(q=>{const [x,y]=rot(q[0]-c.x,q[1]-c.y,-c.a);return x>=r[0]&&x<=r[2]&&y>=r[1]&&y<=r[3]});
	}
	function sites(ref,occ,rect,cost,filter=()=>true){const c=by[ref],out=[];for(let x=rect[0];x<=rect[2]+1e-7;x+=.25)for(let y=rect[1];y<=rect[3]+1e-7;y+=.25)for(const a of [0,45,90,135,180,225,270,315]){
		const v=[x,y,a];set(c,v);if(fits(c,occ)&&filter(c))out.push({v,cost:cost(c),poly:poly(c)});
	}out.sort((a,b)=>a.cost-b.cost);return out}
	const c18=sites("C18",fixed,[2.25,27,7.75,34.5],c=>dist(pad(c,"1"),pad(u,"23")));
	const pairs=[];
	for(const c of c18.slice(0,12)){
		set(by.C18,c.v);
		const xs=sites("X1",[...fixed,c.poly],[2.75,28.5,7.75,35.5],x=>dist(pad(x,"1"),pad(u,"21"))+dist(pad(x,"3"),pad(u,"22"))*.75,corridorClear);
		for(const x of xs.slice(0,6))pairs.push({c:c.v,x:x.v,cost:c.cost*2+x.cost});
	}
	pairs.sort((a,b)=>a.cost-b.cost);
	const tried=[],best=[];
	for(const p of pairs.slice(0,limit)){
		for(const r of moving)set(by[r],orig[r]);set(by.C18,p.c);set(by.X1,p.x);
		const occ=[...fixed,poly(by.C18),poly(by.X1)];
		let failed=null;
		for(const ref of ["R14","C22","C23","R15","C10","C11","C19"]){
			const [ox,oy,oa]=orig[ref],isClock=["R14","C22","C23"].includes(ref);
			const cost=c=>ref==="R14"?dist(pad(c,"1"),pad(u,"22"))+dist(pad(c,"2"),pad(by.X1,"3")):ref==="C22"?dist(pad(c,"1"),pad(by.X1,"1")):ref==="C23"?dist(pad(c,"1"),pad(by.X1,"3")):dist([c.x,c.y],[ox,oy])+(c.a===oa?0:.1);
			const ss=sites(ref,occ,[2.25,26,12.75,37.5],cost,isClock?corridorClear:()=>true);
			if(!ss.length){failed=ref;break}
			set(by[ref],ss[0].v);occ.push(ss[0].poly);
		}
		if(failed){tried.push({p,failed});continue}
		const model=JSON.parse(JSON.stringify(M)),q=routeModel(model,null,0,null,false,{protectCrystal:true,localOnly:true,wideEndpoints:true});
		const passed=q.localResults.filter(x=>x.ok).length,r={p,passed,localResults:q.localResults,positions:Object.fromEntries(moving.map(r=>[r,[by[r].x,by[r].y,by[r].a]]))};
		tried.push(r);if(passed===q.localResults.length){best.push({...r,model,route:q});break}
	}
	return {c18Candidates:c18.length,pairCandidates:pairs.length,tried,best};
}
module.exports={searchClock};
if(require.main===module){
	const fs=require("node:fs"),path=require("node:path"),p=__dirname,{routeModel}=require("./route-rgb-draft.cjs");
	const M=JSON.parse(fs.readFileSync(path.join(p,"pcb-14.8-rgb-model.json"),"utf8"));
	fs.writeFileSync(path.join(p,"0116-014-clock-cluster-study.json"),JSON.stringify(searchClock(M,routeModel))+"\n");
}
