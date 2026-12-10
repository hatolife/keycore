// 既存配線の水晶保護修復を比較試験する。採用PCBは変更しない。
const fs=require("node:fs"),path=require("node:path");
const {routeModel}=require("./route-rgb-draft.cjs"),{auditRouting}=require("./audit-routing-0116.cjs"),p=__dirname;
const read=n=>JSON.parse(fs.readFileSync(path.join(p,n),"utf8"));
const M=read("pcb-14.8-rgb-model.json"),B=read("pcb-14.8-rgb-routes.json");
for(const mode of [0,1]){
	const route=routeModel(M,B,mode,null,false,{protectCrystal:true}),audit=auditRouting(M,route);
	const lostPreviouslyComplete=Object.entries(B.connectionGroups).filter(([n,g])=>n!=="GND"&&g.length===1&&route.connectionGroups[n].length!==1).map(([n])=>n);
	const result={mode,complete:route.validation.nonGroundComplete,remaining:route.validation.minRemaining,shorts:route.validation.shorts.length,clearance:route.validation.clearanceViolations.length,crystal:route.priorityTrial.crystalViolations.length,crystalAudit:audit.crystalSignalIntrusions.length,ground:route.validation.groundStitch,usb:audit.usbPairs,missing:Object.keys(route.validation.incomplete),seeds:route.seedResults.filter(x=>!x[1]).map(x=>x[0]),lostPreviouslyComplete};
	fs.writeFileSync(path.join(p,"0116-066-crystal-repair-mode"+mode+".json"),JSON.stringify({result,route,audit})+"\n");
}
