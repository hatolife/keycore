// 0116: U5.5のVBUSとC1の専用帰還を接続する現行レビュー案。製造不可。
const fs=require("node:fs"),path=require("node:path"),assert=require("node:assert/strict");
const {spawnSync}=require("node:child_process");
const {routeModel}=require("./route-rgb-draft.cjs"),{trial:before}=require("./trial-u5-vbus-0116.cjs");
function trial(){
	const {model:M,route:R}=before(),same=(a,b)=>JSON.stringify(a)===JSON.stringify(b);
	const tracks=R.tracks.slice(),vias=R.vias.slice();
	function indices(net,layer,pts){
		return pts.slice(1).map((b,i)=>{
			const idx=tracks.findIndex(t=>t.net===net&&t.layer===layer&&same(t.a,pts[i])&&same(t.b,b));
			assert.ok(idx>=0,"unexpected route baseline "+net);return idx;
		});
	}
	function replace(net,layer,old,points,width){
		const ids=indices(net,layer,old),origin=tracks[ids[0]],rs=points.slice(1).map((b,i)=>({...origin,a:points[i],b,width}));
		for(const idx of ids.toSorted((a,b)=>b-a))tracks.splice(idx,1);
		tracks.splice(ids[0],0,...rs);
	}
	assert.equal(vias.filter(v=>v.net==="GND"&&same(v.c,[7.125,12.65])).length,1);
	const gv=vias.findIndex(v=>v.net==="GND"&&same(v.c,[7.125,12.65]));
	vias[gv]={...vias[gv],c:[6.325,11.9],size:.5,drill:.3};
	replace("GND","F.Cu",[[6.325,12.65],[7.125,12.65]],[[6.325,12.65],[6.325,11.9]],.2);
	replace("USB_D_N","F.Cu",[[5.6,11.7],[5.6,13.25],[6.2,13.85],[6.2,14.1]],[[5.6,11.7],[5.6,13.4],[6.2,14],[6.2,14.1]],.1);
	replace("5V_SYS","In2.Cu",[[8.325,11.875],[9.3,14.7],[10.2,14.7],[10.3,14.8],[10.4,14.8],[10.9,15.3]],[[8.325,11.875],[9,14.1],[9.45,14.5],[10.24,14.5],[10.65,14.91],[10.65,15.08],[10.9,15.3]],.2);
	// Widen isolated debug tails and two via lands without moving the routed centers.
for(const [net,c] of [["GP29",[11.2,50.1]],["RUN",[6,47.7]]]){
	const hit=vias.filter(v=>v.net===net&&same(v.c,c)&&v.size===.45&&v.drill===.2);
	assert.equal(hit.length,1,net);Object.assign(hit[0],{size:.5,drill:.3});
}
for(const [net,points] of [["GP29",[[11.2,50.1],[11.2,50.7],[11.25,50.75]]],["SWDIO",[[7.1,45.8],[6.9,45.8],[6.2,46.5],[6.25,46.5]]],["RUN",[[6,47.7],[6,47.8],[6.7,48.5],[6.75,48.5]]]]){
	for(let i=1;i<points.length;i++){
		const a=points[i-1],b=points[i];
		const hit=tracks.filter(t=>t.net===net&&t.layer==="F.Cu"&&t.width===.1&&((same(t.a,a)&&same(t.b,b))||(same(t.b,a)&&same(t.a,b))));
		assert.equal(hit.length,1,net);hit[0].width=.2;
	}
}
const res=routeModel(M,{...R,tracks,vias},0,null,false,{repairNets:[]});
	for(const k of ["shorts","clearanceViolations","viaSpacing","viaInPad","keepoutViolations","outside"])assert.deepEqual(res.validation[k],[],k);
	assert.equal(res.validation.minRemaining,R.validation.minRemaining);
	for(const [n,g] of Object.entries(R.connectionGroups))assert.deepEqual(res.connectionGroups[n],g,n);
	const delta=r=>r.tracks.filter(t=>t.net==="USB_D_N").reduce((s,t)=>s+Math.hypot(t.a[0]-t.b[0],t.a[1]-t.b[1]),0);
	assert.ok(Math.abs(delta(res)-delta(R))<1e-7);
	return {model:M,route:{...res,selection:R.selection}};
}
assert.ok(process.argv.length<=3,"Usage: node repair-u5-clearance-0116.cjs [NEW_DIRECTORY]");
const q=trial(),out=process.argv[2]?path.resolve(process.argv[2]):__dirname;
if(out!==__dirname)fs.mkdirSync(out);
if(process.argv[2]&&out===__dirname)throw Error("Specify a new output directory or omit the argument");
for(const [name,value] of [["model",q.model],["routes",q.route]])fs.writeFileSync(path.join(out,"pcb-14.8-rgb-"+name+".json"),JSON.stringify(value)+"\n");
const exporter=path.join(out,"export-rgb-draft.cjs");
if(out!==__dirname)fs.copyFileSync(path.join(__dirname,"export-rgb-draft.cjs"),exporter);
const result=spawnSync(process.execPath,[exporter],{stdio:"inherit"});
if(result.error)throw result.error;
if(result.status!==0)throw Error("PCB export failed");
if(out!==__dirname)fs.unlinkSync(exporter);
console.log(q.route.validation.minRemaining,q.route.tracks.length,q.route.vias.length);
