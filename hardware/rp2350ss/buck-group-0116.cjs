// 0116: メーカー推奨DC-DC配置をU1ローカル座標へ移した試験。正式採用ではない。
function groupStudy(base,routeModel,limit=16){
	const clone=x=>JSON.parse(JSON.stringify(x)),M=clone(base),by=Object.fromEntries(M.components.map(c=>[c.ref,c]));
	const L=by.L1;L.pads.forEach(p=>{p.x=p.n==="1"?-1:1;p.w=1;p.h=1.6});L.area=[-1.75,-1.1,1.75,1.1];L.marking.note="Abracon Rev A p.4 recommended land; pad 1 VOUT dot; trial only.";
	const rot=(x,y,a)=>{const t=-a*Math.PI/180;return [x*Math.cos(t)-y*Math.sin(t),x*Math.sin(t)+y*Math.cos(t)]};
	const world=(c,x,y)=>{const p=rot(x,y,c.a);return [c.x+p[0],c.y+p[1]]};
	const local=(c,p)=>rot(p[0]-c.x,p[1]-c.y,-c.a);
	const poly=(c,b=c.area)=>[[b[0],b[1]],[b[2],b[1]],[b[2],b[3]],[b[0],b[3]]].map(p=>world(c,...p));
	const dist=(a,b)=>Math.hypot(a[0]-b[0],a[1]-b[1]);
	const pad=(c,n)=>{const p=c.pads.find(p=>p.n===n);return world(c,p.x,p.y)};
	const round=x=>Math.round(x*1000000)/1000000,angle=x=>(x%360+360)%360;
	function set(c,x,y,a){c.x=round(x);c.y=round(y);c.a=angle(a)}
	function rel(c,x,y,a){const p=world(by.U1,x,y);set(c,...p,by.U1.a+a)}
	function intersects(a,b){for(const p of [a,b])for(let i=0;i<2;i++){const dx=p[i+1][0]-p[i][0],dy=p[i+1][1]-p[i][1],n=Math.hypot(dx,dy),pr=q=>q.map(v=>(v[0]*dy-v[1]*dx)/n),x=pr(a),y=pr(b);if(Math.max(...x)+.05<=Math.min(...y)||Math.max(...y)+.05<=Math.min(...x))return false}return true}
	const pth=M.components.filter(c=>["J2","J3"].includes(c.ref)).flatMap(c=>c.pads.map(p=>({q:world(c,p.x,p.y),r:p.w/2+.05})));
	const fixed=M.components.filter(c=>c.area&&(c.ref==="J1"||c.y>M.cut||c.ref==="U1"));
	function fits(c,occupied){return poly(c).every(p=>p[0]>=.25&&p[0]<=M.width-.25&&p[1]>=.25&&p[1]<=M.cut-.5)&&!pth.some(({q,r})=>{const [x,y]=local(c,q),b=c.area;return Math.hypot(Math.max(b[0]-x,x-b[2],0),Math.max(b[1]-y,y-b[3],0))<r-1e-8})&&!occupied.some(p=>p.ref!==c.ref&&intersects(poly(c),poly(p)))}
	const snap=refs=>Object.fromEntries(refs.map(ref=>[ref,[by[ref].x,by[ref].y,by[ref].a]]));
	const restore=p=>Object.entries(p).forEach(([ref,v])=>set(by[ref],...v));
	const original=snap(M.components.map(c=>c.ref)),buck=["L1","C4","C5","C6","R5"],clock=["C18","X1","R14","C22","C23"];
	const link={L1:[["2","U1","48",3]],C4:[["1","U1","49",2],["2","U1","47",2]],C5:[["1","L1","1",2],["1","U1","50",2],["2","U1","47",2]],C6:[["1","U1","46",2]],R5:[["2","C6","1",2]],C18:[["1","U1","23",4]],X1:[["1","U1","21",2],["3","U1","22",.7]],R14:[["1","U1","22",2],["2","X1","3",2]],C22:[["1","X1","1",2]],C23:[["1","X1","3",2]],U5:[["1","J1","A6",2],["3","J1","A7",2]],D1:[["2","J1","A4B9",2]],U4:[["1","D1","1",2]],C1:[["1","U4","1",2],["2","U4","2",2]],C2:[["1","U4","5",2],["2","U4","2",2]],C3:[["1","U5","5",2],["2","U5","2",2]],R1:[["1","J1","A5",2]],R2:[["1","J1","B5",2]],R3:[["1","U5","6",1],["2","U1","52",2]],R4:[["1","U5","4",1],["2","U1","51",2]],U3:[["9","U1","32",1],["10","U1","33",1]],R12:[["2","U3","9",2]],R13:[["2","U3","10",2]],R6:[["2","U2","1",2]],R7:[["1","R6","1",2]]};
	link.U2=by.U2.pads.filter(p=>p.net.startsWith("QSPI")).map(p=>[p.n,"U1",by.U1.pads.find(q=>q.net===p.net).n,1]);
	function score(ref,placed){return (link[ref]||[]).filter(([,r])=>placed.has(r)).reduce((s,[n,r,p,w])=>s+w*dist(pad(by[ref],n),pad(by[r],p)),0)}
	function site(ref,occupied,placed,range=4,step=.25,filter=()=>true){
		const c=by[ref],[ox,oy,oa]=original[ref];let best=null;
		const angles=[...new Set([oa,0,45,90,135,180,225,270,315])];
		for(const a of angles)for(let y=Math.max(8.25,Math.floor((oy-range)*4)/4);y<=Math.min(M.cut-.5,oy+range);y+=step)for(let x=2.25;x<=M.width-2.25;x+=step){
			set(c,x,y,a);const cost=score(ref,placed)+dist([x,y],[ox,oy])*(link[ref]?.length?.22:1)+(a===angle(oa)?0:.02);
			if(best&&cost>=best.cost)continue;if(fits(c,occupied)&&filter(c))best={v:[c.x,c.y,c.a],cost};
		}
		if(!best){restore({[ref]:original[ref]});return false}set(c,...best.v);occupied.push(c);placed.add(ref);return true;
	}
	// C18を水晶部品より先に置き、保護領域がDVDD局所通路を塞がないようにする。
	const cand=[];
	for(const x of [-1.5,-1,-.5,0,.5,1,1.5,2])for(const y of [-4.55,-4.8,-5.05])for(const cs of [.9,1.1,1.4])for(const cx of [-1,-.5,0,.5])for(const lx of [-2,-1.5,-1,-.5,0,.5,1])for(const la of [0,45,90,315]){
		rel(by.C4,x,y,0);rel(by.C5,x+cx,y-cs,0);rel(by.L1,x+cx+lx,y-cs-1.45,la);const occ=[...fixed];
		let ok=true;for(const ref of ["C4","C5","L1"]){if(!fits(by[ref],occ)){ok=false;break}occ.push(by[ref])}if(!ok)continue;
		const placed=new Set(["U1","L1","C4","C5"]);let cost=["L1","C4","C5"].reduce((s,r)=>s+score(r,placed),0)+Math.abs(la===315?-45:la)*.025;
		cand.push({positions:snap(["L1","C4","C5"]),cost,template:{x,y,cs,cx,lx,la}});
	}
	cand.sort((a,b)=>a.cost-b.cost);
	const tried=[],success=[],localCandidates=[];
	// 局所回路の試験と全体配置を分離する。未配置部品を除いた局所モデルは採用不可。
	for(const item of cand.slice(0,limit)){
		restore(original);restore(item.positions);const occupied=[...fixed,...["L1","C4","C5"].map(r=>by[r])],placed=new Set(occupied.map(c=>c.ref).concat(["J2","J3"]));
		let failure=null;
		for(const ref of ["C6","R5","C18","X1","R14","C22","C23"]){
			const filter=ref==="X1"||ref==="R14"||ref==="C22"||ref==="C23"?c=>{
				const b=c.body.slice();for(const p of c.pads){b[0]=Math.min(b[0],p.x-p.w/2);b[1]=Math.min(b[1],p.y-p.h/2);b[2]=Math.max(b[2],p.x+p.w/2);b[3]=Math.max(b[3],p.y+p.h/2)}
				const r=[b[0]-.65,b[1]-.65,b[2]+.65,b[3]+.65],p=poly(c,r);
				const a=pad(by.U1,"23"),z=pad(by.C18,"1");
				return !Array.from({length:21},(_,i)=>[a[0]+(z[0]-a[0])*i/20,a[1]+(z[1]-a[1])*i/20]).some(q=>{const [x,y]=local(c,q);return x>=r[0]&&x<=r[2]&&y>=r[1]&&y<=r[3]});
			}:()=>true;
			if(!site(ref,occupied,placed,6,.25,filter)){failure=ref;break}
		}
		if(failure){tried.push({template:item.template,cost:item.cost,failure});continue}
		const partial=clone(M);partial.components=partial.components.filter(c=>placed.has(c.ref));
		const q=routeModel(partial,null,0,null,false,{protectCrystal:true,localOnly:true,exactLocalOnly:false,outputFirst:true});
		const passed=q.localResults.filter(x=>x.ok).length,localLength=q.localResults.reduce((s,x)=>s+x.length,0),positions=snap([...buck,...clock]);
		const record={template:item.template,cost:item.cost,passed,total:q.localResults.length,localLength,localResults:q.localResults,positions};
		tried.push(record);localCandidates.push(record);
	}
	localCandidates.sort((a,b)=>b.passed-a.passed||a.localLength-b.localLength);
	for(const item of localCandidates.slice(0,4)){
		restore(original);restore(item.positions);const occupied=[...fixed,...buck.concat(clock).map(r=>by[r])],placed=new Set(occupied.map(c=>c.ref).concat(["J2","J3"]));
		let failure=null;
		for(const ref of ["U5","D1","U4","U2","C1","C2","C3","R1","R2","R3","R4","U3","R12","R13","R6","R7",...M.components.filter(c=>c.area&&c.y<M.cut).map(c=>c.ref)]){
			if(placed.has(ref))continue;
			if(!site(ref,occupied,placed,8,.25)){failure=ref;break}
		}
		item.fullPlacementFailure=failure;
		if(failure)continue;
		const model=clone(M),q=routeModel(model,null,0,null,false,{protectCrystal:true,localOnly:true,outputFirst:true});
		success.push({...item,passed:q.localResults.filter(x=>x.ok).length,localResults:q.localResults,localLength:q.localResults.reduce((s,x)=>s+x.length,0),model});
	}
	success.sort((a,b)=>b.passed-a.passed||a.localLength-b.localLength);
	return {templateCandidates:cand.length,tried,localBest:localCandidates.slice(0,3),best:success.slice(0,3)};
}
module.exports={groupStudy};
if(require.main===module){
	const fs=require("node:fs"),p=require("node:path"),{routeModel}=require("./route-rgb-draft.cjs"),d=__dirname;
	const M=JSON.parse(fs.readFileSync(p.join(d,"pcb-14.8-rgb-model.json"),"utf8"));
	fs.writeFileSync(p.join(d,"0116-003-buck-group-study.json"),JSON.stringify(groupStudy(M,routeModel),null,"\t")+"\n");
}
