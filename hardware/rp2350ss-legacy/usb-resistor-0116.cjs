// 0116: USB直列抵抗を一組として近接配置し、重要局所配線を維持できるか試験する。
function searchUsbResistors(base,routeModel,limit=12){
	const M=JSON.parse(JSON.stringify(base.model)),by=Object.fromEntries(M.components.map(c=>[c.ref,c]));
	const rot=(x,y,a)=>{const t=-a*Math.PI/180;return [x*Math.cos(t)-y*Math.sin(t),x*Math.sin(t)+y*Math.cos(t)]};
	const pt=(c,x,y)=>{const p=rot(x,y,c.a);return [c.x+p[0],c.y+p[1]]};
	const poly=c=>[[c.area[0],c.area[1]],[c.area[2],c.area[1]],[c.area[2],c.area[3]],[c.area[0],c.area[3]]].map(p=>pt(c,...p));
	const overlap=(a,b)=>{for(const p of [a,b])for(let i=0;i<2;i++){const dx=p[i+1][0]-p[i][0],dy=p[i+1][1]-p[i][1],l=Math.hypot(dx,dy),pr=q=>q.map(v=>(v[0]*dy-v[1]*dx)/l),x=pr(a),y=pr(b);if(Math.max(...x)+.05<=Math.min(...y)||Math.max(...y)+.05<=Math.min(...x))return false}return true};
	const dist=(a,b)=>Math.hypot(a[0]-b[0],a[1]-b[1]),pad=(c,n)=>{const p=c.pads.find(p=>p.n===n);return pt(c,p.x,p.y)};
	const fixed=M.components.filter(p=>p.area&&!["R3","R4"].includes(p.ref)).map(poly),pth=M.components.filter(c=>["J2","J3"].includes(c.ref)).flatMap(c=>c.pads.map(p=>({q:pt(c,p.x,p.y),r:p.w/2+.05})));
	const set=(c,p)=>Object.assign(c,{x:p.x,y:p.y,a:p.a});
	function sites(ref){
		const c=by[ref],out=[];for(let x=7;x<=13.75;x+=.125)for(let y=16;y<=25.5;y+=.125)for(const a of [0,45,90,135,180,225,270,315]){
			set(c,{x,y,a});const pp=poly(c);
			if(pp.some(q=>q[0]<.25||q[0]>M.width-.25||q[1]>M.cut-.5)||fixed.some(q=>overlap(pp,q))||pth.some(({q,r})=>{const [u,v]=rot(q[0]-x,q[1]-y,-a),b=c.area;return Math.hypot(Math.max(b[0]-u,u-b[2],0),Math.max(b[1]-v,v-b[3],0))<r}))continue;
			const to=dist(pad(c,"2"),pad(by.U1,ref==="R3"?"52":"51")),from=dist(pad(c,"1"),pad(by.U5,ref==="R3"?"6":"4"));
			out.push({x,y,a,pp,to,from});
		}return out;
	}
	const s3=sites("R3"),s4=sites("R4"),pairs=[];
	for(const p of s3)for(const n of s4){
		if(p.a!==n.a||dist([p.x,p.y],[n.x,n.y])>2||overlap(p.pp,n.pp))continue;
		const cost=2*(p.to+n.to)+.4*(p.from+n.from)+3*Math.abs(p.to-n.to)+Math.abs(p.from-n.from)+dist([p.x,p.y],[n.x,n.y]);
		pairs.push({p:{x:p.x,y:p.y,a:p.a},n:{x:n.x,y:n.y,a:n.a},cost});
	}
	pairs.sort((a,b)=>a.cost-b.cost);
	const usb=[[["R3.2","U1.52"],["R4.2","U1.51"]],[["U5.6","R3.1"],["U5.4","R4.1"]],[["J1.A6","U5.1"],["J1.A7","U5.3"]],[["J1.B6","U5.1"],["J1.B7","U5.3"]]],tried=[],best=[];
	for(const p of pairs.slice(0,limit)){
		set(by.R3,p.p);set(by.R4,p.n);
		const r=routeModel(M,null,0,null,false,{protectCrystal:true,localOnly:true,wideEndpoints:true,clockLocalOrder:base.clockOrder,earlyPowerLinks:base.links,reserveUsbPairs:usb});
		const q={p,local:r.localResults.filter(x=>x.ok).length,power:r.powerLinks.every(x=>x.ok),usb:r.reservedPairs};tried.push(q);
		if(q.local===14&&q.power&&q.usb.every(x=>x.ok)){best.push({...q,model:JSON.parse(JSON.stringify(M)),route:r,clockOrder:base.clockOrder,links:base.links});break}
	}
	return {sites3:s3.length,sites4:s4.length,pairs:pairs.length,tried,best};
}
module.exports={searchUsbResistors};
if(require.main===module){
	const fs=require("node:fs"),path=require("node:path"),p=__dirname,{routeModel}=require("./route-rgb-draft.cjs");
	const base=JSON.parse(fs.readFileSync(path.join(p,"0116-020-power-link-priority-trial.json"),"utf8"));
	fs.writeFileSync(path.join(p,"0116-064-usb-resistor-study.json"),JSON.stringify(searchUsbResistors(base,routeModel))+"\n");
}
