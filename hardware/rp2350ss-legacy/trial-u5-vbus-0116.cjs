// 0116: U5.5のVBUS接続比較。現行PCBは更新しない。
const fs=require("node:fs"),path=require("node:path"),assert=require("node:assert/strict");
const {spawnSync}=require("node:child_process"),{routeModel}=require("./route-rgb-draft.cjs");
const {repairUSBPower}=require("./repair-usb-power-0116.cjs");
function trial(){
	const {model:M,route:R}=repairUSBPower(require("./0116-001-before-cc-model.json"),require("./0116-002-before-cc-routes.json"),routeModel);
	const same=(a,b)=>JSON.stringify(a)===JSON.stringify(b);
	const c=M.components.find(c=>c.ref==="C1");assert.equal(c.y,12.25);c.y=12.65;
	const changes=[
	 ['5V_SYS','F.Cu',[7.9,12.2],[7.925,12.25],[7.9,12.2],[7.925,12.65]],
	 ['GND','F.Cu',[6.325,12.25],[7.125,12.25],[6.325,12.65],[7.125,12.65]],
	 ['USB_D_N','F.Cu',[5.6,11.7],[5.6,12.8],[5.6,11.7],[5.6,13.25]],
	 ['USB_D_N','F.Cu',[5.6,12.8],[6.2,13.4],[5.6,13.25],[6.2,13.85]],
	 ['USB_D_N','F.Cu',[6.2,13.4],[6.2,14.1],[6.2,13.85],[6.2,14.1]],
	 ['5V_SYS','F.Cu',[9.1,13],[7.6,13],[7.925,12.65],[8.325,11.875]],
	 ['5V_SYS','In2.Cu',[7.6,13],[9.3,14.7],[8.325,11.875],[9.3,14.7]],
	];
	const tracks=[...R.tracks],vias=[...R.vias];
	for(const [net,layer,a,b,x,y] of changes){const index=tracks.findIndex(t=>t.net===net&&t.layer===layer&&same(t.a,a)&&same(t.b,b));assert.ok(index>=0);tracks[index]={...tracks[index],a:x,b:y};}
	function via(net,original,pos,size,drill){const i=vias.findIndex(v=>v.net===net&&same(v.c,original));assert.ok(i>=0);vias[i]={...vias[i],c:pos,size,drill};}
	via("GND",[7.125,12.25],[7.125,12.65],.45,.2);
	via("5V_SYS",[7.6,13],[8.325,11.875],.5,.3);
	const net="USB_VBUS",kind="usb-vbus-u5";
	const points=[["F.Cu",[[7.125,10.925],[7.125,11.775]]],["In2.Cu",[[7.125,11.775],[6.8,11.3],[6.1,10.6],[5.7,10.1]]]];
	for(const [layer,p] of points)for(let i=1;i<p.length;i++)tracks.push({net,layer,a:p[i-1],b:p[i],width:.2,kind});
	vias.push({net,c:[7.125,11.775],size:.5,drill:.3,kind});
	const next=routeModel(M,{...R,tracks,vias},0,null,false,{repairNets:[]});
	for(const k of ["shorts","clearanceViolations","viaSpacing","viaInPad","keepoutViolations","outside"])assert.deepEqual(next.validation[k],[],k);
	assert.equal(next.validation.minRemaining,R.validation.minRemaining-1);
	assert.equal(next.connectionGroups.USB_VBUS.length,1);
	for(const [n,g] of Object.entries(R.connectionGroups))if(n!==net)assert.deepEqual(next.connectionGroups[n],g,n);
	const length=r=>r.tracks.filter(t=>t.net==="USB_D_N").reduce((s,t)=>s+Math.hypot(t.a[0]-t.b[0],t.a[1]-t.b[1]),0);assert.ok(Math.abs(length(next)-length(R))<1e-7);
	return {model:M,route:{...next,selection:R.selection}};
}
module.exports={trial};
if(require.main===module){
	if(process.argv.length!==3)throw Error("Usage: node trial-u5-vbus-0116.cjs NEW_DIRECTORY");
	const q=trial(),out=path.resolve(process.argv[2]);
	fs.mkdirSync(out);
	for(const [name,value] of [["model",q.model],["routes",q.route]])fs.writeFileSync(path.join(out,"pcb-14.8-rgb-"+name+".json"),JSON.stringify(value)+"\n");
	const exporter=path.join(out,"export-rgb-draft.cjs");
	fs.copyFileSync(path.join(__dirname,"export-rgb-draft.cjs"),exporter);
	const result=spawnSync(process.execPath,[exporter],{stdio:"inherit"});
	if(result.error)throw result.error;
	if(result.status!==0)throw Error("PCB export failed");
	fs.unlinkSync(exporter);
}
