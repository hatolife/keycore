// 0116: ポート隙間回避候補を起点に、R4をR3の高さへ上げL1の姿勢/位置・C12の向きを変えて、U4下の配線通路が空くかを再配線で比較する。現行PCBは変更しない。製造不可。
const fs=require("node:fs"),path=require("node:path");
const {routeModel}=require("./route-rgb-draft.cjs"),{auditRouting}=require("./audit-routing-0116.cjs"),{portGapViolations,courtyard}=require("./port-gap-0116.cjs"),{writeCandidate}=require("./u1-port-clear-0116.cjs");
const SRC=path.join(__dirname,"0116-u1-port-clear-candidate"),HALF=.9;
const CHECKS=["shorts","clearanceViolations","viaSpacing","viaInPad","keepoutViolations","outside"];
function overlaps(M,refs){
	// 変更部品と他部品の暫定実装領域（外接矩形）の重なりを検出する。0.05 mmまでの接触は許容する。
	const hit=(a,b)=>Math.min(a[2],b[2])-Math.max(a[0],b[0])>.05&&Math.min(a[3],b[3])-Math.max(a[1],b[1])>.05;
	return refs.some(r=>{const c=M.components.find(c=>c.ref===r),a=courtyard(c);return M.components.some(o=>o!==c&&o.area&&o.ref!=="J2"&&o.ref!=="J3"&&hit(a,courtyard(o)))||a[1]<.25;});
}
function apply(base,v){
	const M=JSON.parse(JSON.stringify(base)),by=Object.fromEntries(M.components.map(c=>[c.ref,c]));
	Object.assign(by.R4,{x:v.r4[0],y:v.r4[1]});Object.assign(by.L1,{x:v.l1[0],y:v.l1[1],a:v.l1[2]});by.C12.a=v.c12;
	return M;
}
// U4直下（暫定実装領域内）を通る他ネットの配線・ビア数を数える。
function underU4(M,R){
	const u=courtyard(M.components.find(c=>c.ref==="U4")),own=new Set(["5V_SYS","GND","3V3"]),inb=p=>p[0]>u[0]&&p[0]<u[2]&&p[1]>u[1]&&p[1]<u[3];
	return {tracks:R.tracks.filter(t=>!own.has(t.net)&&(inb(t.a)||inb(t.b)||inb([(t.a[0]+t.b[0])/2,(t.a[1]+t.b[1])/2]))).length,vias:R.vias.filter(x=>!own.has(x.net)&&inb(x.c)).length};
}
function main(){
	const base=JSON.parse(fs.readFileSync(path.join(SRC,"pcb-14.8-rgb-model.json"),"utf8")),rows=[];let best=null;
	const variants=[{r4:[8.25,18.25],l1:[10,19.75,270],c12:90,label:"baseline"}];
	for(const r4 of [[8.25,16.75],[8.25,16.5],[8.75,16.75],[7.95,16.75]])for(const a of [270,0,180])for(const x of [9.5,10,10.5,11])for(const y of [19.25,19.75,20.25,20.75])for(const c12 of [90,270])variants.push({r4,l1:[x,y,a],c12,label:"grid"});
	for(const v of variants){
		const M=apply(base,v),row={...v};
		if(overlaps(M,["R4","L1","C12"])){continue}
		const r=routeModel(M,null,0,null,false,{protectCrystal:true,portGaps:true}),val=r.validation,pv=portGapViolations(M,r,HALF);
		Object.assign(row,{nonGroundComplete:val.nonGroundComplete,minRemaining:val.minRemaining,vias:r.vias.length,segments:r.tracks.length,crystalIntrusions:auditRouting(M,r).crystalSignalIntrusions.length,portViolations:pv.components.length+pv.tracks.length+pv.vias.length,validationErrors:CHECKS.filter(k=>val[k]?.length),underU4:underU4(M,r)});
		rows.push(row);console.log(JSON.stringify(row));
		const clean=!row.portViolations&&!row.validationErrors.length&&!row.crystalIntrusions;
		const better=e=>e.nonGroundComplete>best.row.nonGroundComplete||(e.nonGroundComplete===best.row.nonGroundComplete&&(e.minRemaining<best.row.minRemaining||(e.minRemaining===best.row.minRemaining&&e.vias<best.row.vias)));
		if(clean&&v.label==="grid"&&(!best||better(row)))best={t:{model:M},r,row};
	}
	fs.writeFileSync(path.join(__dirname,"0116-l1-channel-sweep.json"),JSON.stringify({schemaVersion:1,note:"R4をR3の高さへ、L1姿勢/位置・C12向きの掃引。空配線から再配線。採用なし、正式DRC未実施。",rows},null,"\t")+"\n");
	if(best){writeCandidate(best,path.join(__dirname,"0116-l1-channel-candidate"));console.log("BEST",JSON.stringify(best.row))}else console.log("no clean candidate");
}
main();
