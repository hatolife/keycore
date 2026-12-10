// 0116: R1位置変更とCC1/CC2修復を固定済みの旧モデルから再現する。
function repairCC(model,baseline,routeModel){
	const M=JSON.parse(JSON.stringify(model)),B=JSON.parse(JSON.stringify(baseline)),same=(a,b)=>Math.hypot(a[0]-b[0],a[1]-b[1])<1e-6;
	const c=M.components.find(c=>c.ref==="R1");if(c.x!==5||c.y!==9||c.a!==270)throw Error("unexpected R1 baseline");
	const old=B.tracks.filter(t=>t.net==="GND"&&t.kind==="ground-stitch"&&same(t.a,[5,9.5]));if(old.length!==1)throw Error("unexpected R1 GND branch");
	const via=old[0].b;
	if(B.tracks.some(t=>t.net==="GND"&&t!==old[0]&&[t.a,t.b].some(p=>same(p,via))))throw Error("shared old via");
	if(B.vias.filter(v=>v.net==="GND"&&same(v.c,via)).length!==1)throw Error("unexpected old via");
	B.tracks=B.tracks.filter(t=>t!==old[0]);B.vias=B.vias.filter(v=>!(v.net==="GND"&&same(v.c,via)));B.groundStitch=B.groundStitch.filter(t=>t!=="R1.2");
	Object.assign(c,{x:13,y:6.75,a:90});
	let R=routeModel(M,B,0,null,false,{repairNets:["CC2","CC1"],repairGroundTags:["R1.2"]});
	for(const n of ["CC1","CC2"])if(R.connectionGroups[n].length!==1)throw Error("unconnected "+n);
	for(const k of ["shorts","clearanceViolations","viaSpacing","viaInPad","keepoutViolations","outside"])if(R.validation[k].length)throw Error(k);
	if(!R.groundStitch.includes("R1.2")||R.validation.groundStitch!==baseline.validation.groundStitch)throw Error("ground stitch regression");
	for(const [n,g] of Object.entries(baseline.connectionGroups))if(n!=="GND"&&g.length===1&&R.connectionGroups[n].length!==1)throw Error("lost "+n);
	const fixed=t=>!["CC1","CC2","GND"].includes(t.net);
	for(const k of ["tracks","vias"])if(JSON.stringify(baseline[k].filter(fixed))!==JSON.stringify(R[k].filter(fixed)))throw Error("non-target copper changed");
	const previous=R;
	const first=R.tracks.findIndex(t=>t.net==="CC1"&&t.layer==="F.Cu"&&same(t.a,[8.65,7.32]));
	const oldPoints=[[8.65,7.32],[8.7,7.3],[8.8,7.2],[8.8,6.6],[8.9,6.5],[9.2,6.5],[9.9,5.8],[10,5.8],[10.1,5.7],[11.2,5.7],[11.3,5.6],[11.4,5.6],[11.5,5.5],[12,5.5],[12.2,5.7],[12.3,5.7],[12.3,5.8],[12.4,5.9],[12.4,6.6],[13,7.2],[13,7.25]];
	const path=R.tracks.slice(first,first+oldPoints.length-1);
	if(first<0||path.length!==oldPoints.length-1||!path.every((t,i)=>t.net==="CC1"&&t.layer==="F.Cu"&&t.width===.1&&same(t.a,oldPoints[i])&&same(t.b,oldPoints[i+1])))throw Error("unexpected CC1 NPTH baseline");
	const points=[[8.65,7.32],[8.65,6.82],[8.74,6.73],[8.74,6.635],[8.875,6.5],[9.1,6.5],[10.13,5.47],[12.45,5.47],[12.45,6.7],[13,7.25]];
	const tracks=R.tracks.slice();
	tracks.splice(first,path.length,...points.slice(0,-1).map((a,i)=>({...path[0],a,b:points[i+1]})));
	R=routeModel(M,{...R,tracks},0,null,false,{repairNets:[]});
	for(const k of ["shorts","clearanceViolations","viaSpacing","viaInPad","keepoutViolations","outside"])if(R.validation[k].length)throw Error("CC1 NPTH repair: "+k);
	if(JSON.stringify(R.connectionGroups)!==JSON.stringify(previous.connectionGroups)||JSON.stringify(R.vias)!==JSON.stringify(previous.vias)||JSON.stringify(R.tracks.filter(t=>t.net!=="CC1"))!==JSON.stringify(previous.tracks.filter(t=>t.net!=="CC1")))throw Error("CC1 NPTH repair regression");
	R.repairTrial=previous.repairTrial;
	R.localResults=baseline.localResults;R.selection={name:"0116-cc-r1-relocation-and-npth-clearance",baselineModel:"0116-001-before-cc-model.json",baselineRoutes:"0116-002-before-cc-routes.json",formalDRC:false};
	return {model:M,route:R};
}
module.exports={repairCC};
if(require.main===module){
	const fs=require("node:fs"),path=require("node:path"),{routeModel}=require("./route-rgb-draft.cjs"),p=__dirname;
	const read=n=>JSON.parse(fs.readFileSync(path.join(p,n),"utf8"));
	const q=repairCC(read("0116-001-before-cc-model.json"),read("0116-002-before-cc-routes.json"),routeModel);
	for(const [name,value] of [["model",q.model],["routes",q.route]])fs.writeFileSync(path.join(p,"pcb-14.8-rgb-"+name+".json"),JSON.stringify(value)+"\n");
}
