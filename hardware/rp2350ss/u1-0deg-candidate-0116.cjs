// 0116: U1 0度・縦-0.75/横+0.5 mm、R14/X1をU1端子順に合わせて手動固定した比較候補を生成する。U1回転は原則変更のため利用者判断待ち、現行PCBは変更しない。製造不可。
const fs=require("node:fs"),path=require("node:path"),{spawnSync}=require("node:child_process");
const {placementTrial}=require("./placement-wide-0116.cjs"),{routeModel}=require("./route-rgb-draft.cjs"),{auditRouting}=require("./audit-routing-0116.cjs");
const KEY=/^(XIN|XOUT|XTAL_OUT|QSPI_.*|USB_.*|1V1|VREG_.*|CC[12])$/;
function main(){
	const out=path.join(__dirname,"0116-088-u1-0deg-candidate");
	const B=JSON.parse(JSON.stringify(require("./pcb-14.8-rgb-model.json")));B.components.find(c=>c.ref==="U1").a=0;
	// R14はU1.22直下に縦置き、X1は180度でXTAL_OUTをR14側、XINをU1.21側へ向ける。
	const t=placementTrial(B,-0.75,270,0,0.5,8,{R14:[-0.4,5.15,270],X1:[-1.6,7.8,180]});
	if(!t.ok)throw Error(t.reason);
	const r=routeModel(t.model,null,0,null,false,{protectCrystal:true}),v=r.validation,a=auditRouting(t.model,r);
	for(const k of ["shorts","clearanceViolations","viaSpacing","viaInPad","keepoutViolations","outside"])if(v[k]?.length)throw Error(k);
	const summary={nonGroundComplete:v.nonGroundComplete,nonGroundTotal:v.nonGroundTotal,minRemaining:v.minRemaining,crystalIntrusions:a.crystalSignalIntrusions.length,segments:r.tracks.length,vias:r.vias.length,incompleteKeyNets:Object.keys(v.incomplete).filter(n=>KEY.test(n)),incomplete:Object.keys(v.incomplete)};
	fs.mkdirSync(out,{recursive:true});
	fs.writeFileSync(path.join(out,"pcb-14.8-rgb-model.json"),JSON.stringify(t.model)+"\n");
	fs.writeFileSync(path.join(out,"pcb-14.8-rgb-routes.json"),JSON.stringify(r)+"\n");
	fs.writeFileSync(path.join(out,"summary.json"),JSON.stringify(summary,null,"\t")+"\n");
	const ex=path.join(out,"export-rgb-draft.cjs");fs.copyFileSync(path.join(__dirname,"export-rgb-draft.cjs"),ex);
	const s=spawnSync(process.execPath,[ex],{stdio:"inherit"});fs.unlinkSync(ex);if(s.status!==0)throw Error("export failed");
	console.log(JSON.stringify(summary));
}
main();
