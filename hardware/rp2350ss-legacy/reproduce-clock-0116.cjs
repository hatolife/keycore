// 0116: 比較用局所成立PCBと幅探索を再現する。現行PCBは上書きしない。
const fs=require("node:fs"),path=require("node:path"),p=__dirname;
const {routeModel}=require("./route-rgb-draft.cjs"),{groupStudy}=require("./buck-group-0116.cjs");
const read=n=>JSON.parse(fs.readFileSync(path.join(p,n),"utf8")),write=(n,x)=>fs.writeFileSync(path.join(p,n),JSON.stringify(x)+"\n");
if(process.argv.length>2){
	const width=Number(process.argv[2]),dy=Number(process.argv[3]);
	if(![14.8,15.4].includes(width)||![0,2.54].includes(dy))throw Error("expected width 14.8/15.4 and shift 0/2.54");
	const M=read("pcb-14.8-rgb-model.json"),dx=width-M.width;M.width=width;
	for(const c of M.components){if(c.ref==="J3")c.x+=dx;else if(c.ref!=="J2")c.x+=dx/2;if(c.ref==="U1")c.y+=dy}
	write("0116-071-width-"+width+"-shift-"+dy+".reproduced.json",{width,dy,...groupStudy(M,routeModel,3)});
}else{
	const B=read("0116-015-clock-order-trials.json").best[0],plan=read("routing-priority.json");
	const R=routeModel(B.model,null,0,plan,true,{protectCrystal:true,wideEndpoints:true,wideLocalOnly:true,clockLocalOrder:B.order});
	if(R.localResults.some(q=>!q.ok))throw Error("local routing regression");
	write("0116-016-clock-priority-candidate.reproduced.json",{model:B.model,order:B.order,route:R});
}
