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
	const R=routeModel(M,B,0,null,false,{repairNets:["CC2","CC1"],repairGroundTags:["R1.2"]});
	for(const n of ["CC1","CC2"])if(R.connectionGroups[n].length!==1)throw Error("unconnected "+n);
	for(const k of ["shorts","clearanceViolations","viaSpacing","viaInPad","keepoutViolations","outside"])if(R.validation[k].length)throw Error(k);
	if(!R.groundStitch.includes("R1.2")||R.validation.groundStitch!==baseline.validation.groundStitch)throw Error("ground stitch regression");
	for(const [n,g] of Object.entries(baseline.connectionGroups))if(n!=="GND"&&g.length===1&&R.connectionGroups[n].length!==1)throw Error("lost "+n);
	const fixed=t=>!["CC1","CC2","GND"].includes(t.net);
	for(const k of ["tracks","vias"])if(JSON.stringify(baseline[k].filter(fixed))!==JSON.stringify(R[k].filter(fixed)))throw Error("non-target copper changed");
	R.localResults=baseline.localResults;R.selection={name:"0116-cc-r1-relocation",baselineModel:"0116-before-cc-model.json",baselineRoutes:"0116-before-cc-routes.json",formalDRC:false};
	return {model:M,route:R};
}
module.exports={repairCC};
if(require.main===module){
	const fs=require("node:fs"),path=require("node:path"),{routeModel}=require("./route-rgb-draft.cjs"),p=__dirname;
	const read=n=>JSON.parse(fs.readFileSync(path.join(p,n),"utf8"));
	const q=repairCC(read("0116-before-cc-model.json"),read("0116-before-cc-routes.json"),routeModel);
	for(const [name,value] of [["model",q.model],["routes",q.route]])fs.writeFileSync(path.join(p,"pcb-14.8-rgb-"+name+".json"),JSON.stringify(value)+"\n");
}
