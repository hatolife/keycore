// 0116: 現行配置を起点にL1/C5だけを再配置する。正式設計への採用は別判定。
function searchBuckPair(base,routeModel,limit=12){
	const M=JSON.parse(JSON.stringify(base)),by=Object.fromEntries(M.components.map(c=>[c.ref,c])),L=by.L1,C=by.C5;
	for(const p of L.pads){p.x=p.n==="1"?-1:1;p.w=1;p.h=1.6}L.area=[-1.75,-1.1,1.75,1.1];L.marking.note="Manufacturer recommended land dimensions; trial only.";
	const rot=(x,y,a)=>{const t=-a*Math.PI/180;return [x*Math.cos(t)-y*Math.sin(t),x*Math.sin(t)+y*Math.cos(t)]};
	const pt=(c,x,y)=>{const p=rot(x,y,c.a);return [c.x+p[0],c.y+p[1]]};
	const poly=c=>[[c.area[0],c.area[1]],[c.area[2],c.area[1]],[c.area[2],c.area[3]],[c.area[0],c.area[3]]].map(p=>pt(c,...p));
	const overlap=(a,b)=>{for(const p of [a,b])for(let i=0;i<2;i++){const dx=p[i+1][0]-p[i][0],dy=p[i+1][1]-p[i][1],l=Math.hypot(dx,dy),pr=q=>q.map(v=>(v[0]*dy-v[1]*dx)/l),x=pr(a),y=pr(b);if(Math.max(...x)+.05<=Math.min(...y)||Math.max(...y)+.05<=Math.min(...x))return false}return true};
	const movable=["C4","R6","R3","R4","C12","C14","C15"];const original=Object.fromEntries(movable.map(ref=>[ref,{x:by[ref].x,y:by[ref].y,a:by[ref].a}]));const fixed=M.components.filter(c=>c.area&&!["L1","C5",...movable].includes(c.ref)).map(c=>poly(c));
	const pth=M.components.filter(c=>["J2","J3"].includes(c.ref)).flatMap(c=>c.pads.map(p=>({q:pt(c,p.x,p.y),r:p.w/2+.05})));
	const pad=(c,n)=>{const p=c.pads.find(p=>p.n===n);return pt(c,p.x,p.y)},dist=(a,b)=>Math.hypot(a[0]-b[0],a[1]-b[1]);
	const assign=(c,p)=>Object.assign(c,{x:p.x,y:p.y,a:p.a});
	function sites(c,rect,angles,obstacles=fixed){
		const out=[];for(let x=rect[0];x<=rect[2];x+=.25)for(let y=rect[1];y<=rect[3];y+=.25)for(const a of angles){
			const p={x,y,a};assign(c,p);const pp=poly(c);
			if(pp.some(p=>p[0]<.25||p[0]>M.width-.25||p[1]>M.cut-.5)||obstacles.some(q=>overlap(pp,q))||pth.some(({q,r})=>{const [u,v]=rot(q[0]-x,q[1]-y,-a),b=c.area;return Math.hypot(Math.max(b[0]-u,u-b[2],0),Math.max(b[1]-v,v-b[3],0))<r}))continue;
			out.push({...p,poly:pp,p1:pad(c,"1"),p2:pad(c,"2")});
		}return out;
	}
	const ls=sites(L,[8.75,18,12.25,25],[0,45,90,135,180,225,270,315]),cs=sites(C,[8.75,17,12.75,25],[0,45,90,135,180,225,270,315]);
	const u=by.U1,lx=pad(u,"48"),fb=pad(u,"50"),pg=pad(u,"47"),pairs=[];
	for(const l of ls)for(const c of cs){if(overlap(l.poly,c.poly))continue;const cost=3*dist(l.p2,lx)+2*dist(l.p1,c.p1)+2*dist(c.p1,fb)+2*dist(c.p2,pg);pairs.push({l:{x:l.x,y:l.y,a:l.a},c:{x:c.x,y:c.y,a:c.a},cost})}
	pairs.sort((a,b)=>a.cost-b.cost);
	const tried=[],best=[];
	for(const p of pairs.slice(0,limit)){
		assign(L,p.l);assign(C,p.c);for(const ref of movable)assign(by[ref],original[ref]);
		const occ=[...fixed,poly(L),poly(C)],moved=[];let failed=null;
		for(const ref of movable){
			const c=by[ref],o=original[ref];
			if(!occ.some(q=>overlap(poly(c),q))){occ.push(poly(c));continue}
			const choices=sites(c,[Math.max(.75,o.x-5),Math.max(8.25,o.y-5),Math.min(M.width-.75,o.x+5),o.y+5],[o.a,0,45,90,135,180,225,270,315],occ);
			const cost=v=>dist([v.x,v.y],[o.x,o.y])+(v.a===o.a?0:.15)+(ref==="C4"?2*dist(v.p1,pad(u,"49"))+2*dist(v.p2,pg):0);
			choices.sort((a,b)=>cost(a)-cost(b));
			if(!choices.length){failed=ref;break}
			assign(c,choices[0]);occ.push(poly(c));moved.push(ref);
		}
		if(failed){tried.push({p,failed,moved});continue}
		const q=routeModel(M,null,0,null,false,{protectCrystal:true,localOnly:true});
		const local=q.localResults.filter(x=>!["XIN","XOUT","XTAL_OUT"].includes(x.net)&&x.b!=="C18.1"),passed=local.filter(x=>x.ok).length;
		const r={p,moved,passed,total:local.length,localResults:q.localResults};tried.push(r);
		if(passed===local.length)best.push({...r,model:JSON.parse(JSON.stringify(M)),route:q});
	}
	return {lSites:ls.length,cSites:cs.length,pairs:pairs.length,tried,best:best.slice(0,3)};
}
module.exports={searchBuckPair};
if(require.main===module){
	const fs=require("node:fs"),path=require("node:path"),p=__dirname,{routeModel}=require("./route-rgb-draft.cjs");
	const M=JSON.parse(fs.readFileSync(path.join(p,"pcb-14.8-rgb-model.json"),"utf8"));
	fs.writeFileSync(path.join(p,"0116-005-buck-pair-expanded-study.json"),JSON.stringify(searchBuckPair(M,routeModel))+"\n");
}
