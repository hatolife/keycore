// 0116: USB並走成立配置を固定し、L1推奨ランドとC4/C5の組配置を比較する。
function studyL1(base,routeModel,limit=12,width=base.model.width){
	const M=JSON.parse(JSON.stringify(base.model)),dx=width-M.width;M.width=width;
	for(const c of M.components){if(c.ref==="J3")c.x+=dx;else if(c.ref!=="J2")c.x+=dx/2}
	const by=Object.fromEntries(M.components.map(c=>[c.ref,c])),moving=["L1","C4","C5","C12","C14","C15","R3","R4","R6","U2","C17"];
	const orig=Object.fromEntries(moving.map(r=>[r,[by[r].x,by[r].y,by[r].a]]));
	const L=by.L1;for(const p of L.pads){p.x=p.n==="1"?-1:1;p.w=1;p.h=1.6}L.area=[-1.75,-1.1,1.75,1.1];L.marking.note="Abracon Rev A p.4 recommended land; trial only.";
	const rot=(x,y,a)=>{const t=-a*Math.PI/180;return [x*Math.cos(t)-y*Math.sin(t),x*Math.sin(t)+y*Math.cos(t)]};
	const pt=(c,x,y)=>{const p=rot(x,y,c.a);return [c.x+p[0],c.y+p[1]]},pad=(c,n)=>{const p=c.pads.find(p=>p.n===n);return pt(c,p.x,p.y)};
	const poly=c=>[[c.area[0],c.area[1]],[c.area[2],c.area[1]],[c.area[2],c.area[3]],[c.area[0],c.area[3]]].map(p=>pt(c,...p));
	const overlap=(a,b)=>{for(const p of [a,b])for(let i=0;i<2;i++){const dx=p[i+1][0]-p[i][0],dy=p[i+1][1]-p[i][1],l=Math.hypot(dx,dy),pr=q=>q.map(v=>(v[0]*dy-v[1]*dx)/l),x=pr(a),y=pr(b);if(Math.max(...x)+.05<=Math.min(...y)||Math.max(...y)+.05<=Math.min(...x))return false}return true};
	const dist=(a,b)=>Math.hypot(a[0]-b[0],a[1]-b[1]),set=(c,v)=>Object.assign(c,{x:v[0],y:v[1],a:v[2]});
	const fixed=M.components.filter(c=>c.area&&!moving.includes(c.ref)).map(poly),pth=M.components.filter(c=>["J2","J3"].includes(c.ref)).flatMap(c=>c.pads.map(p=>({q:pt(c,p.x,p.y),r:p.w/2+.05})));
	function fits(c,occ){const p=poly(c);return p.every(q=>q[0]>=.25&&q[0]<=M.width-.25&&q[1]>=.25&&q[1]<=M.cut-.5)&&!occ.some(q=>overlap(p,q))&&!pth.some(({q,r})=>{const [x,y]=rot(q[0]-c.x,q[1]-c.y,-c.a),b=c.area;return Math.hypot(Math.max(b[0]-x,x-b[2],0),Math.max(b[1]-y,y-b[3],0))<r})}
	function sites(ref,occ,rect,angles,cost,step=.25){const c=by[ref],out=[];for(let x=rect[0];x<=rect[2];x+=step)for(let y=rect[1];y<=rect[3];y+=step)for(const a of angles){
		const v=[x,y,a];set(c,v);if(fits(c,occ))out.push({v,cost:cost(c),poly:poly(c)});
	}out.sort((a,b)=>a.cost-b.cost);return out}
	const u=by.U1,ls=sites("L1",fixed,[9.25,18.5,width-2.25,23],[225,270,315,0,90,180],c=>3*dist(pad(c,"2"),pad(u,"48"))+.15*dist([c.x,c.y],orig.L1));
	const cand=[];
	for(const l of ls.slice(0,12)){
		set(L,l.v);
		const c4=sites("C4",[...fixed,l.poly],[9.25,19,width-1.5,25.5],[0,45,90,135,180,225,270,315],c=>dist(pad(c,"1"),pad(u,"49"))+dist(pad(c,"2"),pad(u,"47")));
		for(const a of c4.slice(0,4)){
			set(by.C4,a.v);
			const c5=sites("C5",[...fixed,l.poly,a.poly],[9.25,18,width-1.5,25],[0,45,90,135,180,225,270,315],c=>dist(pad(c,"1"),pad(L,"1"))+dist(pad(c,"1"),pad(u,"50"))+dist(pad(c,"2"),pad(u,"47")));
			for(const b of c5.slice(0,3))cand.push({l:l.v,c4:a.v,c5:b.v,cost:l.cost+a.cost+b.cost});
		}
	}
	cand.sort((a,b)=>a.cost-b.cost);const tried=[],best=[];
	for(const p of cand.slice(0,limit)){
		for(const ref of moving)set(by[ref],orig[ref]);set(L,p.l);set(by.C4,p.c4);set(by.C5,p.c5);
		const occ=[...fixed,poly(L),poly(by.C4),poly(by.C5)];let failed=null;
		// 抵抗は左右順を維持して同じ高さに配置する。
		let pair=null;
		for(let dx=-.5;dx<=.75;dx+=.125)for(let dy=-2;dy<=.5;dy+=.125)for(const gap of [.875,1,1.125]){
			const p=[orig.R3[0]+dx,orig.R3[1]+dy,270],n=[p[0]+gap,p[1],270];set(by.R3,p);set(by.R4,n);
			if(!fits(by.R3,occ)||!fits(by.R4,[...occ,poly(by.R3)]))continue;
			const cost=Math.hypot(dx,dy)+Math.abs(gap-.875);
			if(!pair||cost<pair.cost)pair={p,n,cost};
		}
		if(!pair){tried.push({p,failed:"R3/R4"});continue}
		set(by.R3,pair.p);set(by.R4,pair.n);occ.push(poly(by.R3),poly(by.R4));
		for(const ref of ["U2","C17","R6","C12","C14","C15"]){
			const c=by[ref],o=orig[ref];if(fits(c,occ)){occ.push(poly(c));continue}
			const ss=sites(ref,occ,[Math.max(.75,o[0]-3),Math.max(9,o[1]-3),Math.min(M.width-.75,o[0]+3),o[1]+3],ref==="U2"?[0,180]:[...new Set([o[2],0,45,90,180,270,315])],c=>dist([c.x,c.y],o)+(c.a===o[2]?0:.5));
			if(!ss.length){failed=ref;break}set(c,ss[0].v);occ.push(ss[0].poly);
		}
		if(failed){tried.push({p,failed});continue}
		const options={...base.options,localOnly:true,rotatedL1Keepout:true},R=routeModel(M,null,0,null,false,options),local=R.localResults.filter(x=>x.ok).length,power=R.powerLinks.every(x=>x.ok),usb=R.reservedPairs.map(x=>({ok:x.ok,delta:x.lengthDelta,method:x.method,parallel:x.parallelLength}));
		const q={p,local,localFailures:R.localResults.filter(x=>!x.ok).map(x=>x.a+"-"+x.b),power,usb,positions:Object.fromEntries(moving.map(r=>[r,[by[r].x,by[r].y,by[r].a]]))};tried.push(q);
		if(local===14&&power&&usb.every(x=>x.ok)&&usb.slice(0,2).every(x=>x.method==="coupled-inner"))best.push({...q,model:JSON.parse(JSON.stringify(M)),options,route:R});
	}
	return {width,lSites:ls.length,candidates:cand.length,tried,best:best.slice(0,2)};
}
module.exports={studyL1};
if(require.main===module){
	const fs=require("node:fs"),path=require("node:path"),d=__dirname,{routeModel}=require("./route-rgb-draft.cjs");
	const C=JSON.parse(fs.readFileSync(path.join(d,"0116-037-usb-branch-priority-trial.json"),"utf8"));
	const width=Number(process.argv[2]||C.model.width);
	fs.writeFileSync(path.join(d,"0116-072-usb-l1-expanded-"+width+".json"),JSON.stringify(studyL1(C,routeModel,8,width))+"\n");
}
