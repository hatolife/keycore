// 0116: 成立済みUSB・電源局所経路を基準にL1のみ微調整する。
function refineL1(base,study,routeModel,limit=16){
	const M=JSON.parse(JSON.stringify(base.model)),by=Object.fromEntries(M.components.map(c=>[c.ref,c])),moving=["L1"];
	for(const [ref,[x,y,a]] of Object.entries(study.tried[2].positions))Object.assign(by[ref],{x,y,a});
	const L=by.L1;for(const p of L.pads){p.x=p.n==="1"?-1:1;p.w=1;p.h=1.6}L.area=[-1.75,-1.1,1.75,1.1];L.marking.note="Abracon Rev A p.4 recommended land; trial only.";
	const orig=[L.x,L.y,L.a];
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

	const u=by.U1,ss=sites("L1",fixed,[orig[0]-.75,orig[1]-.75,orig[0]+.75,orig[1]+1.25],[270,225,315],c=>dist(pad(c,"2"),pad(u,"48"))+.25*dist([c.x,c.y],orig),.125);
	const tried=[],best=[];
	for(const p of ss.slice(0,limit)){
		set(L,p.v);const options={...base.options,localOnly:true,rotatedL1Keepout:true},R=routeModel(M,null,0,null,false,options),local=R.localResults.filter(x=>x.ok).length,power=R.powerLinks.every(x=>x.ok),usb=R.reservedPairs.map(x=>({ok:x.ok,delta:x.lengthDelta,method:x.method,parallel:x.parallelLength}));
		const q={p:p.v,local,failed:R.localResults.filter(x=>!x.ok).map(x=>x.a+"-"+x.b),power,usb};tried.push(q);
		if(local===14&&power&&usb.every(x=>x.ok)&&usb.slice(0,2).every(x=>x.method==="coupled-inner")){best.push({...q,model:JSON.parse(JSON.stringify(M)),options,route:R});break}
	}
	return {sites:ss.length,tried,best};
}
module.exports={refineL1};
if(require.main===module){
	const fs=require("node:fs"),path=require("node:path"),d=__dirname,{routeModel}=require("./route-rgb-draft.cjs"),read=n=>JSON.parse(fs.readFileSync(path.join(d,n),"utf8"));
	fs.writeFileSync(path.join(d,"0116-074-usb-l1-refine-trials.json"),JSON.stringify(refineL1(read("0116-037-usb-branch-priority-trial.json"),read("0116-073-usb-l1-vertical-14.8.json"),routeModel))+"\n");
}
