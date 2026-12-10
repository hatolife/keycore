// 0116のQSPI局所配線探索を比較し、既存データには書き込まない。
const assert=require("node:assert/strict");
const {routeModel}=require("./route-rgb-draft.cjs");
const M=require("./pcb-14.8-rgb-model.json"),R=require("./pcb-14.8-rgb-routes.json");

function stats(r,n){
	const tracks=r.tracks.filter(t=>t.net===n);
	return {
		groups:r.connectionGroups[n].length,
		length_mm:tracks.reduce((sum,t)=>sum+Math.hypot(t.a[0]-t.b[0],t.a[1]-t.b[1]),0),
		layer_count:new Set(tracks.map(t=>t.layer)).size,
		vias:r.vias.filter(v=>v.net===n).length,
	};
}
const findings=[];
const orders=[["QSPI_SD0","QSPI_SCLK"],["QSPI_SCLK","QSPI_SD0"],["QSPI_SD3","QSPI_SCLK"]];
for(const searchClearance of [.1,.2])for(const repairNets of orders){
	const r=routeModel(M,R,0,null,false,{repairNets,wideEndpoints:true,searchClearance});
	assert.deepEqual(r.tracks.filter(t=>!repairNets.includes(t.net)),R.tracks.filter(t=>!repairNets.includes(t.net)));
	assert.deepEqual(r.vias.filter(v=>!repairNets.includes(v.net)),R.vias.filter(v=>!repairNets.includes(v.net)));
	findings.push({
		repair_order:repairNets, search_clearance_mm:searchClearance,
		remaining:r.validation.minRemaining, nets:Object.fromEntries(repairNets.map(n=>[n,stats(r,n)])),
		model_violations:Object.fromEntries(["shorts","clearanceViolations","viaSpacing","viaInPad","keepoutViolations","outside"].map(k=>[k,r.validation[k].length])),
	});
}
console.log(JSON.stringify({accepted_for_fabrication:false,
	note:"Search constraint only; the model's .10 mm geometric audit, pad/via construction, filled KiCad DRC and electrical QA are separate.",
	baseline_remaining:R.validation.minRemaining,findings},null,2));
