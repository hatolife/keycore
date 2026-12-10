// 0116: 14.8mm幅でU1下方移動・L1角度・U2移動を掃引し、配置後に水晶保護領域有効の全体再配線で比較する。採否判断用、現行PCBは変更しない。
const fs=require("node:fs"),path=require("node:path");
const {placementTrial}=require("./placement-wide-0116.cjs"),{routeModel}=require("./route-rgb-draft.cjs"),{auditRouting}=require("./audit-routing-0116.cjs");
function main(){
	const base=require("./pcb-14.8-rgb-model.json"),rows=[];
	// U1は-45度のため頂点がJ2/J3のPTHランド間（ピッチ2.54mm）に収まる位置だけが成立する。
	for(const dy of [-2.54,0,2.54,5.08])for(const dx of [-.25,0,.25])for(const lAngle of [225,270,315])for(const u2 of [0,1]){
		const u2dy=u2?dy:0,t=placementTrial(base,dy,lAngle,u2dy,dx,8);
		if(!t.ok){rows.push({dy,dx,lAngle,u2dy,ok:false,reason:t.reason});continue}
		const r=routeModel(t.model,null,0,null,false,{protectCrystal:true,rotatedL:lAngle!==270&&lAngle!==90}),a=auditRouting(t.model,r);
		rows.push({dy,dx,lAngle,u2dy,ok:true,nonGroundComplete:r.validation.nonGroundComplete,minRemaining:r.validation.minRemaining,crystalIntrusions:a.crystalSignalIntrusions.length,segments:r.tracks.length,vias:r.vias.length,placement:Object.fromEntries(t.model.components.filter(c=>c.y<t.model.cut).map(c=>[c.ref,[c.x,c.y,c.a]]))});
		const x=rows.at(-1);console.log(dy,dx,lAngle,u2dy,x.nonGroundComplete,x.minRemaining,x.crystalIntrusions);
	}
	fs.writeFileSync(path.join(__dirname,"0116-086-u1-placement-sweep.json"),JSON.stringify({schemaVersion:1,width:base.width,note:"placementTrial greedy placement; provisional lands/courtyards; full reroute from empty with protectCrystal; baseline current PCB is staged repair 39/60; not adopted; no formal DRC",rows},null,"\t")+"\n");
	for(const x of rows.filter(x=>!x.ok))console.log(x.dy,x.dx,x.lAngle,x.u2dy,x.reason);
}
main();
