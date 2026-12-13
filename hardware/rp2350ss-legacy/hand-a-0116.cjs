// 0116 step23: 配置・配線を手で（座標を直接）指定する。探索は行わず、routeModelは検証と出力用（全ペアを結線済みとして与える）。
// 使い方: node hand-step23-0116.cjs 入力ディレクトリ 出力ディレクトリ
const fs=require("node:fs"),path=require("node:path");
const {routeModel}=require("./route-rgb-draft.cjs"),{writeCandidate}=require("./u1-port-clear-0116.cjs"),{gridImages}=require("./grid-overlay-0116.cjs"),{courtyard}=require("./port-gap-0116.cjs"),TPL=require("./usb-template-0116.cjs");
const CHECKS=["shorts","clearanceViolations","viaSpacing","viaInPad","keepoutViolations","outside"];
function main(){
	const [inDir,out]=process.argv.slice(2),M=JSON.parse(fs.readFileSync(path.join(__dirname,inDir,"pcb-14.8-rgb-model.json"),"utf8")),by=Object.fromEntries(M.components.map(c=>[c.ref,c]));
	const put=(r,x,y,a)=>{by[r].x=x;by[r].y=y;by[r].a=a};
	// 配置（手指定）。U5=(7.4,11.55)、U4右寄せ、R1/R2はJ1のA5/B5直下に縦置き、R3/R4はU5の左に横一列、C3-R9-R10は左端、D1は反転（5V側が右）、C1はD1とU4の間に横置き。
	put("U5",7.4,11.55,0);put("U4",10.78,10,90);put("R1",8.65,8.95,270);put("R2",5.65,8.95,270);
	put("R3",4.8,10.6,180);put("R4",4.8,12.5,180);put("C3",4.45,8.95,270);put("R9",3.6,8.95,270);put("R10",2.75,8.95,90);
	put("D1",4.32,14.4,0);put("C1",11,12.5,180);
	const F=TPL.build(M),T=F.tracks,V=F.vias,C=F.connect;
	const tr=(net,layer,pts)=>{for(let i=1;i<pts.length;i++)T.push({net,layer,a:pts[i-1],b:pts[i],width:.09,kind:"hand"})};
	const via=(net,x,y)=>V.push({net,c:[x,y],size:.45,drill:.2,kind:"hand"});
	const con=(net,...p)=>{for(let i=1;i<p.length;i++)C.push([net,p[0],p[i]])};
	// CC1/CC2。
	tr("CC1","F.Cu",[[8.65,7.32],[8.65,8.45]]);con("CC1","J1.A5","R1.1");
	tr("CC2","F.Cu",[[5.65,7.32],[5.65,8.45]]);con("CC2","J1.B5","R2.1");
	// USB_D_P/N: テンプレートに加え、R3/R4をU5のピン1/3へ（U5内部でピン6/4と結線）。
	tr("USB_D_P","F.Cu",[[5.3,10.6],[6.35,10.6]]);con("USB_D_P","U5.1","R3.1","U5.6");
	tr("USB_D_N","F.Cu",[[5.3,12.5],[6.35,12.5]]);con("USB_D_N","U5.4","R4.1","U5.3");
	// USB_VBUS 右: J1.A4B9から x=9.3 の縦線でD1.2へ。U5.5は右へ分岐。
	tr("USB_VBUS","F.Cu",[[9.8,7.32],[9.8,7.97],[9.3,8.47],[9.3,13],[8.8,13.5],[6.2,13.5],[5.72,13.98]]);
	tr("USB_VBUS","F.Cu",[[8.45,11.55],[9.3,11.55]]);
	// USB_VBUS 左: J1.A9B4からC3.1、R9.1へ。右の縦線とはB.Cuで y=10.1 を横断。
	tr("USB_VBUS","F.Cu",[[5,7.32],[5,9.9],[5.05,9.95]]);tr("USB_VBUS","F.Cu",[[4.45,8.45],[3.6,8.45]]);tr("USB_VBUS","F.Cu",[[4.45,8.45],[5,8.45]]);
	via("USB_VBUS",5.05,9.95);tr("USB_VBUS","B.Cu",[[5.05,9.95],[5.2,10.1],[9.3,10.1]]);via("USB_VBUS",9.3,10.1);
	con("USB_VBUS","J1.A4B9","D1.2","U5.5","J1.A9B4","C3.1","R9.1");C.push(["USB_VBUS","J1.A4B9","J1.A9B4"]);
	// 5V_SYS: U4.1→D1.1、U4.3→C1.1、C1.1→D1.1。
	tr("5V_SYS","F.Cu",[[9.83,11.05],[9.83,11.4],[10.1,11.75],[11.73,11.75]]);	// U4.1→U4.3の横線へ。
	tr("5V_SYS","F.Cu",[[11.73,11.05],[11.73,13.3]]);via("5V_SYS",11.73,13.3);	// U4.3→C1.1(通過)→B.Cuへ。
	tr("5V_SYS","B.Cu",[[11.73,13.3],[2.92,13.3]]);via("5V_SYS",2.92,13.3);		// B.CuでU5の下を左へ横断（D1左側）。
	tr("5V_SYS","F.Cu",[[2.92,13.3],[2.92,14.1]]);									// D1.1へ。
	con("5V_SYS","U4.1","U4.3","D1.1","C1.1");
	// VBUS_SENSE。
	tr("VBUS_SENSE","F.Cu",[[2.75,9.45],[3.6,9.45]]);con("VBUS_SENSE","R9.2","R10.1");
	const RM=JSON.parse(JSON.stringify(M,(k,v)=>k==="net"&&v==="GND"?"NC":v)),r=routeModel(RM,null,0,null,false,{generic:true,usbInternalLinks:true,noInner:true,fixed:{tracks:T,vias:V,connect:C}}),v=r.validation;
	const bad=CHECKS.filter(k=>v[k]?.length);
	const row={step:out,input:inDir,incomplete:Object.keys(v.incomplete),bad,vias:r.vias.length,lengthMm:+r.tracks.reduce((s,t)=>s+Math.hypot(t.a[0]-t.b[0],t.a[1]-t.b[1]),0).toFixed(2),bottom:Math.max(...M.components.map(c=>courtyard(c)[3]))};
	console.log(JSON.stringify(row));for(const k of bad)console.log(k,JSON.stringify(v[k]).slice(0,600));
	writeCandidate({t:{model:M},r,row:{...row,note:"A'案(D1左): 手配置・手配線。GNDは結線なし。"}},path.join(__dirname,out));
	gridImages(path.join(__dirname,out));
}
main();
