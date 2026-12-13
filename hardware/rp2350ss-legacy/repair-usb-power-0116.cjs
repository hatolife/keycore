// 0116: CC1修正を維持し、USBコネクタのVBUS枝とESD接地を改善する。
const {repairCC}=require("./repair-cc-0116.cjs");

function repairUSBPower(model,baseline,routeModel){
	const {model:M,route:R}=repairCC(model,baseline,routeModel);
	const net="USB_VBUS",layer="F.Cu",kind="usb-vbus-local";
	const same=(a,b)=>a.length===b.length&&a.every((v,i)=>v===b[i]);
	const from=[5,7.32],via=[5.9,6.3],endpoint=[7.8,8.1];
	const source=R.connectionGroups[net].find(g=>g.includes("J1.A9B4"));
	const sink=R.connectionGroups[net].find(g=>g.includes("J1.A4B9"));
	if(source?.length!==1||!sink||!R.tracks.some(t=>t.net===net&&t.layer==="In2.Cu"&&[t.a,t.b].some(p=>same(p,endpoint))))throw Error("unexpected USB_VBUS endpoints");
	const gnd=R.tracks.filter(t=>t.net==="GND"&&t.layer===layer&&same(t.a,[7.125,8.825])&&same(t.b,[7.125,9.625])&&t.width===.1);
	if(gnd.length!==1)throw Error("unexpected U5 ground branch");
	const add=(layer,p)=>p.slice(1).map((b,i)=>({net,layer,a:p[i],b,width:.2,kind}));
	const tracks=[
		...R.tracks.map(t=>t===gnd[0]?{...t,width:.3}:t),
		...add(layer,[from,[5.1,6.7],[5.1,6.6],[5.2,6.5],[5.2,6.4],[5.8,6.4],via]),
		...add("In2.Cu",[via,[7.3,7.7],endpoint]),
	];
	const vias=[...R.vias,{net,c:via,size:.5,drill:.3,kind}];
	const result=routeModel(M,{...R,tracks,vias},0,null,false,{repairNets:[]});
	const identical=(a,b)=>JSON.stringify(a)===JSON.stringify(b);
	for(const k of ["shorts","clearanceViolations","viaSpacing","viaInPad","keepoutViolations","outside"])if(result.validation[k].length)throw Error("USB local repair: "+k);
	if(!identical(result.tracks,tracks)||!identical(result.vias,vias))throw Error("USB local repair changed supplied copper");
	const expectedGroup=[...source,...sink].sort();
	if(!result.connectionGroups[net].some(g=>identical([...g].sort(),expectedGroup))||
	   result.validation.minRemaining!==R.validation.minRemaining-1||
	   Object.entries(R.connectionGroups).some(([n,g])=>n!==net&&!identical(result.connectionGroups[n],g)))throw Error("USB local repair changed unexpected connectivity");
	result.localResults=R.localResults;result.repairTrial=R.repairTrial;
	result.selection={...R.selection,usbPowerRepair:"0116-vbus-and-esd-ground"};
	return {model:M,route:result};
}

module.exports={repairUSBPower};
if(require.main===module){
	const fs=require("node:fs"),path=require("node:path"),{routeModel}=require("./route-rgb-draft.cjs"),p=__dirname;
	const read=n=>JSON.parse(fs.readFileSync(path.join(p,n),"utf8"));
	const q=repairUSBPower(read("0116-001-before-cc-model.json"),read("0116-002-before-cc-routes.json"),routeModel);
	for(const [name,value] of [["model",q.model],["routes",q.route]])fs.writeFileSync(path.join(p,"pcb-14.8-rgb-"+name+".json"),JSON.stringify(value)+"\n");
}
