// 0116: 水晶保護領域へ侵入する各ネットを保護領域有効で局所再配線し、侵入数・接続・電源品質を比較する。採否判断用、現行PCBは変更しない。
const fs=require("node:fs"),path=require("node:path");
const {routeModel}=require("./route-rgb-draft.cjs"),{auditRouting}=require("./audit-routing-0116.cjs");
function main(){
	const M=require("./pcb-14.8-rgb-model.json"),R=require("./pcb-14.8-rgb-routes.json");
	const base=auditRouting(M,R).crystalSignalIntrusions.length,rows=[];
	for(const nets of [["LED_CTL"],["GP10"],["GP11"],["GP7"],["SWDIO"],["1V1"],["3V3"],["LED_CTL","GP10"],["GP10","GP11","GP7","LED_CTL"],["SWDIO","GP11","GP7","GP10","LED_CTL","1V1","3V3"]]){
		const r=routeModel(M,R,0,null,false,{repairNets:nets,protectCrystal:true}),v=r.validation;
		const bad=["shorts","clearanceViolations","viaSpacing","viaInPad","keepoutViolations","outside"].filter(k=>v[k]?.length);
		rows.push({nets,nonGroundComplete:v.nonGroundComplete,baselineComplete:R.validation.nonGroundComplete,validationErrors:bad,crystalIntrusions:auditRouting(M,r).crystalSignalIntrusions.length,baselineIntrusions:base,perNet:Object.fromEntries(nets.map(n=>[n,{before:stat(R,n),after:stat(r,n)}])),segments:r.tracks.length,vias:r.vias.length});
	}
	const out={schemaVersion:1,note:"protectCrystal=0.5mm margin around X1/C22/C23/R14; local repair only; not adopted; no formal DRC",rows};
	fs.writeFileSync(path.join(__dirname,"0116-084-crystal-repair-compare.json"),JSON.stringify(out,null,"\t")+"\n");
	for(const x of rows)console.log(x.nets.join(),x.nonGroundComplete,x.crystalIntrusions,JSON.stringify(x.perNet));
}
function stat(r,n){
	// 中心線長・ビア数・最小幅を求める。
	const t=r.tracks.filter(x=>x.net===n);
	return {mm:+t.reduce((s,x)=>s+Math.hypot(x.a[0]-x.b[0],x.a[1]-x.b[1]),0).toFixed(3),vias:r.vias.filter(v=>v.net===n).length,minWidth:t.length?Math.min(...t.map(x=>x.width)):null};
}
main();
