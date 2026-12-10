// 0116: ポートの隙間・帯に部品/配線/ビアを入れない規則（port-gap-0116.cjs）でU1の角度（45度の倍数）・縦横位置を掃引し、最良候補をPCB/SVG/PNGへ出力する。現行PCBは変更しない。製造不可。
const fs=require("node:fs"),path=require("node:path"),{spawnSync}=require("node:child_process");
const {placementTrial}=require("./placement-wide-0116.cjs"),{routeModel}=require("./route-rgb-draft.cjs"),{auditRouting}=require("./audit-routing-0116.cjs"),{portGapViolations}=require("./port-gap-0116.cjs");
const KEY=/^(XIN|XOUT|XTAL_OUT|QSPI_.*|USB_.*|1V1|VREG_.*|CC[12])$/,PRESET={R14:[-0.4,5.15,270],X1:[-1.6,7.8,180]};
const CHECKS=["shorts","clearanceViolations","viaSpacing","viaInPad","keepoutViolations","outside"];
function evaluate(base,ua,dy,dx,half,lAngle){
	// 1条件の配置と全体再配線を行い、評価値を返す。配置不能なら理由だけ返す。
	const B=JSON.parse(JSON.stringify(base));B.components.find(c=>c.ref==="U1").a=ua;
	const t=placementTrial(B,dy,lAngle,0,dx,8,PRESET,{portBand:half,presetFrame:true});
	const row={u1Angle:ua,dy,dx,half,lAngle};
	if(!t.ok)return {row:{...row,ok:false,reason:t.reason}};
	const r=routeModel(t.model,null,0,null,false,{protectCrystal:true,portGaps:true}),v=r.validation,pv=portGapViolations(t.model,r,half);
	return {t,r,row:{...row,ok:true,nonGroundComplete:v.nonGroundComplete,minRemaining:v.minRemaining,crystalIntrusions:auditRouting(t.model,r).crystalSignalIntrusions.length,portViolations:{components:pv.components.length,tracks:pv.tracks.length,vias:pv.vias.length},validationErrors:CHECKS.filter(k=>v[k]?.length),incompleteKeyNets:Object.keys(v.incomplete).filter(n=>KEY.test(n)),segments:r.tracks.length,vias:r.vias.length}};
}
function writeCandidate(best,dir){
	// モデル・配線・PCB・SVG・PNG・要約を出力する。
	fs.mkdirSync(dir,{recursive:true});
	fs.writeFileSync(path.join(dir,"pcb-14.8-rgb-model.json"),JSON.stringify(best.t.model)+"\n");
	fs.writeFileSync(path.join(dir,"pcb-14.8-rgb-routes.json"),JSON.stringify(best.r)+"\n");
	fs.writeFileSync(path.join(dir,"summary.json"),JSON.stringify(best.row,null,"\t")+"\n");
	const ex=path.join(dir,"export-rgb-draft.cjs");fs.copyFileSync(path.join(__dirname,"export-rgb-draft.cjs"),ex);
	const s=spawnSync(process.execPath,[ex],{stdio:"inherit"});fs.unlinkSync(ex);if(s.status!==0)throw Error("export failed");
}
function main(){
	const base=require("./pcb-14.8-rgb-model.json"),rows=[];let best=null;
	for(const half of [1.1,.9])for(const ua of [0,45,90,135,180,225,270,315])for(const dy of [0,.5,.75,1,1.25,1.5,2])for(const dx of [-.5,-.25,0,.25,.5])for(const lAngle of [270]){
		const e=evaluate(base,ua,dy,dx,half,lAngle);rows.push(e.row);
		if(!e.row.ok)continue;
		console.log(JSON.stringify({...e.row,incompleteKeyNets:undefined}));
		const clean=e.row.portViolations.components+e.row.portViolations.tracks+e.row.portViolations.vias===0&&!e.row.validationErrors.length&&e.row.crystalIntrusions===0;
		if(clean&&(!best||e.row.nonGroundComplete>best.row.nonGroundComplete||(e.row.nonGroundComplete===best.row.nonGroundComplete&&e.row.minRemaining<best.row.minRemaining)))best=e;
	}
	fs.writeFileSync(path.join(__dirname,"0116-090-u1-port-clear-sweep.json"),JSON.stringify({schemaVersion:1,note:"half=ピン中心から部品禁止帯の端までのmm。隙間矩形は全ネットの配線・ビア禁止。貪欲配置+空配線、水晶群は手動固定。採用なし、正式DRC未実施。",rows},null,"\t")+"\n");
	if(best){writeCandidate(best,path.join(__dirname,"0116-089-u1-port-clear-candidate"));console.log("BEST",JSON.stringify(best.row))}else console.log("no clean candidate");
}
if(require.main===module)main();
module.exports={evaluate,writeCandidate};
