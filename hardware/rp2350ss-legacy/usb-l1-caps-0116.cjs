// 0116: 推奨L1ランドを基準にC4/C5を微調整し、局所経路からUSBへ段階的に評価する。
function refineCaps(base,study,routeModel,limit=24){
	const M=JSON.parse(JSON.stringify(base.model)),by=Object.fromEntries(M.components.map(c=>[c.ref,c])),moving=["C4","C5"];
	for(const [ref,[x,y,a]] of Object.entries(study.tried[2].positions))Object.assign(by[ref],{x,y,a});
	const L=by.L1;for(const p of L.pads){p.x=p.n==="1"?-1:1;p.w=1;p.h=1.6}L.area=[-1.75,-1.1,1.75,1.1];L.x=11.375;L.marking.note="Abracon Rev A p.4 recommended land; trial only.";
	const orig=Object.fromEntries(moving.map(r=>[r,[by[r].x,by[r].y,by[r].a]]));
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

	const u=by.U1,cs=sites("C4",fixed,[10.5,22,13,25],[0,45,90,135,180,225,270,315],c=>dist(pad(c,"1"),pad(u,"49"))+dist(pad(c,"2"),pad(u,"47")),.125),cand=[];
	for(const a of cs.slice(0,20)){
		set(by.C4,a.v);
		const bs=sites("C5",[...fixed,a.poly],[10.5,22,13,25],[0,45,90,135,180,225,270,315],c=>dist(pad(c,"1"),pad(L,"1"))+dist(pad(c,"1"),pad(u,"50"))+dist(pad(c,"2"),pad(u,"47")),.125);
		for(const b of bs.slice(0,4))cand.push({a:a.v,b:b.v,cost:a.cost+b.cost});
	}
	cand.sort((a,b)=>a.cost-b.cost);
	const tried=[],best=[];
	for(const p of cand.slice(0,limit)){
		set(by.C4,p.a);set(by.C5,p.b);
		const options={...base.options,localOnly:true,rotatedL1Keepout:true},Q=routeModel(M,null,0,null,false,{...options,reserveUsbPairs:[],earlyPowerLinks:[]});
		const local=Q.localResults.filter(x=>x.ok).length,q={p,local,failed:Q.localResults.filter(x=>!x.ok).map(x=>x.a+"-"+x.b)};tried.push(q);
		if(local!==14)continue;
		const R=routeModel(M,null,0,null,false,options);q.power=R.powerLinks.every(x=>x.ok);q.usb=R.reservedPairs.map(x=>({ok:x.ok,delta:x.lengthDelta,method:x.method,parallel:x.parallelLength}));
		if(q.power&&q.usb.every(x=>x.ok)&&q.usb.slice(0,2).every(x=>x.method==="coupled-inner")){best.push({...q,model:JSON.parse(JSON.stringify(M)),options,route:R});break}
	}
	return {c4Sites:cs.length,candidates:cand.length,tried,best};
}
module.exports={refineCaps};
if(require.main===module){
	const fs=require("node:fs"),path=require("node:path"),d=__dirname,{routeModel}=require("./route-rgb-draft.cjs"),read=n=>JSON.parse(fs.readFileSync(path.join(d,n),"utf8"));
	fs.writeFileSync(path.join(d,"0116-075-usb-l1-caps-trials.json"),JSON.stringify(refineCaps(read("0116-037-usb-branch-priority-trial.json"),read("0116-073-usb-l1-vertical-14.8.json"),routeModel))+"\n");
}
