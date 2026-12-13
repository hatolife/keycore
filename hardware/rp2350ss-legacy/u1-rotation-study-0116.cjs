// 0116: U1を0度にしてPTHピッチ拘束を外し、縦横移動後の貪欲配置と全体再配線（水晶保護有効・優先度計画あり/なし）を比較する。採否判断用、現行PCBは変更しない。
const fs=require("node:fs"),path=require("node:path");
const {placementTrial}=require("./placement-wide-0116.cjs"),{routeModel}=require("./route-rgb-draft.cjs"),{auditRouting}=require("./audit-routing-0116.cjs");
const KEY=/^(XIN|XOUT|XTAL_OUT|QSPI_.*|USB_.*|1V1|VREG_.*|CC[12])$/;
function main(){
	const base=JSON.parse(JSON.stringify(require("./pcb-14.8-rgb-model.json"))),plan=require("./routing-priority.json"),rows=[];
	base.components.find(c=>c.ref==="U1").a=0;
	for(const [dy,dx] of [[-1.25,0],[-1,0],[-0.75,0],[-0.75,.25],[-0.75,.5],[-0.625,.5],[-0.5,-0.5],[-0.5,0],[-0.5,.5],[0,0],[1,0]]){
		const t=placementTrial(base,dy,270,0,dx,8);
		if(!t.ok){rows.push({u1Angle:0,dy,dx,ok:false,reason:t.reason});continue}
		const row={u1Angle:0,dy,dx,lAngle:270,ok:true};
		for(const [name,r] of [["plain",routeModel(t.model,null,0,null,false,{protectCrystal:true})],["priority",routeModel(t.model,null,0,plan,false)]]){
			const v=r.validation,inc=Object.keys(v.incomplete);
			row[name]={nonGroundComplete:v.nonGroundComplete,minRemaining:v.minRemaining,crystalIntrusions:auditRouting(t.model,r).crystalSignalIntrusions.length,validationErrors:["shorts","clearanceViolations","viaSpacing","viaInPad","keepoutViolations","outside"].filter(k=>v[k]?.length),incompleteKeyNets:inc.filter(n=>KEY.test(n))};
		}
		row.placement=Object.fromEntries(t.model.components.filter(c=>c.y<t.model.cut).map(c=>[c.ref,[c.x,c.y,c.a]]));
		rows.push(row);console.log(dy,dx,row.plain.nonGroundComplete,row.plain.incompleteKeyNets.join(" "),"|",row.priority.nonGroundComplete,row.priority.incompleteKeyNets.join(" "));
	}
	fs.writeFileSync(path.join(__dirname,"0116-087-u1-rotation-study.json"),JSON.stringify({schemaVersion:1,width:base.width,note:"U1 rotated -45->0 deg (principle change, user decision required); greedy placement; provisional lands; not adopted; no formal DRC",rows},null,"\t")+"\n");
}
main();
