// 0116 step28: 利用者スケッチ案。U5を左下に270°、U4を中央に180°、D1を右端に縦置きし、配置・配線を座標で直接指定する。
// 使い方: node hand-u5left-0116.cjs 入力ディレクトリ 出力ディレクトリ
const fs=require("node:fs"),path=require("node:path");
const {routeModel}=require("./route-rgb-draft.cjs"),{writeCandidate}=require("./u1-port-clear-0116.cjs"),{gridImages}=require("./grid-overlay-0116.cjs"),{courtyard}=require("./port-gap-0116.cjs");
const CHECKS=["shorts","clearanceViolations","viaSpacing","viaInPad","keepoutViolations","outside"];
function main(){
	const [inDir,out]=process.argv.slice(2),M=JSON.parse(fs.readFileSync(path.join(__dirname,inDir,"pcb-14.8-rgb-model.json"),"utf8")),by=Object.fromEntries(M.components.map(c=>[c.ref,c]));
	const put=(r,x,y,a)=>{by[r].x=x;by[r].y=y;by[r].a=a};
	// 配置（手指定）。
	put("R10",2.75,8.95,90);put("R9",3.6,8.95,270);put("C3",4.45,8.95,270);put("R2",5.8,8.95,270);put("R1",9.15,8.45,0);
	put("U5",4.07,11.65,270);put("U4",8.65,11.65,180);put("D1",11.43,10.15,90);
	put("R4",3.22,13.85,0);put("R3",5.37,13.85,0);put("C1",8.65,14,180);
	const T=[],V=[],C=[];
	const tr=(net,layer,pts)=>{for(let i=1;i<pts.length;i++)T.push({net,layer,a:pts[i-1],b:pts[i],width:.09,kind:"hand"})};
	const via=(net,x,y)=>V.push({net,c:[x,y],size:.45,drill:.2,kind:"hand"});
	const con=(net,...p)=>{for(let i=1;i<p.length;i++)C.push([net,p[0],p[i]])};
	// USB_D_P: B6→U5.1（上段右）。A6はB.Cuで1回跨いで合流（従来テンプレートと同じ）。U5.6→R3.1。
	tr("USB_D_P","F.Cu",[[6.65,7.32],[6.65,8.6],[7.15,9.1],[7.15,9.3],[6.25,10.2],[5.25,10.2]]);
	tr("USB_D_P","F.Cu",[[7.65,7.32],[7.65,8.3]]);via("USB_D_P",7.65,8.3);tr("USB_D_P","B.Cu",[[7.65,8.3],[7.65,8.8],[7.15,9.3]]);via("USB_D_P",7.15,9.3);
	tr("USB_D_P","F.Cu",[[4.95,12.7],[4.95,13.85]]);
	con("USB_D_P","J1.B6","J1.A6","U5.1","U5.6","R3.1");
	// USB_D_N: A7/B7を合流し、U5とU4の間を下りてU5本体下（上下パッド列の間）を左へ通り、U5.3へ下から入る。U5.4→R4.1。
	tr("USB_D_N","F.Cu",[[7.15,7.32],[7.15,8.6],[7.65,9.1]]);tr("USB_D_N","F.Cu",[[8.15,7.32],[8.15,8.6],[7.65,9.1]]);
	tr("USB_D_N","F.Cu",[[7.65,9.1],[7.65,9.4],[6.95,10.1],[6.95,11.1],[6.65,11.4],[3.42,11.4],[3.12,11.1],[3.12,10.9]]);
	tr("USB_D_N","F.Cu",[[2.95,12.7],[2.95,13.85]]);
	con("USB_D_N","J1.A7","J1.B7","U5.3","U5.4","R4.1");
	// CC1/CC2。
	tr("CC1","F.Cu",[[8.65,7.32],[8.65,8.45]]);con("CC1","J1.A5","R1.1");
	tr("CC2","F.Cu",[[5.65,7.32],[5.65,8],[5.8,8.15],[5.8,8.45]]);con("CC2","J1.B5","R2.1");
	// USB_VBUS 左: A9B4→C3.1/R9.1、縦線をC3とR2の間のvia(5.1,9.6)へ。
	tr("USB_VBUS","F.Cu",[[5,7.32],[5,9.5],[5.1,9.6]]);tr("USB_VBUS","F.Cu",[[5,8.45],[3.6,8.45]]);via("USB_VBUS",5.1,9.6);
	// USB_VBUS U5.5: 本体下を右へ出してU5とU4の間のviaへ。
	tr("USB_VBUS","F.Cu",[[4.07,12.7],[4.07,12.4],[4.52,11.95],[5.98,11.95],[6.3,12.27]]);via("USB_VBUS",6.3,12.27);
	// USB_VBUS 右: A4B9→D1.2。R1とU4の間のvia(10,9.4)からもD1.2へ。
	tr("USB_VBUS","F.Cu",[[9.8,7.32],[9.8,7.6],[10.6,8.4],[10.9,8.4]]);
	via("USB_VBUS",10,9.4);tr("USB_VBUS","F.Cu",[[10,9.4],[10.4,9],[10.9,9]]);
	// USB_VBUS B.Cu: 左via→U5.5のvia→右via。
	tr("USB_VBUS","B.Cu",[[5.1,9.6],[5.1,11.07],[6.3,12.27],[9.17,9.4],[10,9.4]]);
	con("USB_VBUS","J1.A4B9","D1.2","U5.5","J1.A9B4","C3.1","R9.1");C.push(["USB_VBUS","J1.A4B9","J1.A9B4"]);
	// 5V_SYS: U4.3とU4.1をU4右側の縦線で結び、D1.1へT字。U4.1→C1.1。
	tr("5V_SYS","F.Cu",[[9.7,10.7],[10.05,10.7],[10.35,11],[10.35,12.3],[10.05,12.6],[9.7,12.6]]);
	tr("5V_SYS","F.Cu",[[10.35,11.55],[10.85,11.55]]);tr("5V_SYS","F.Cu",[[9.7,12.6],[9.7,13.75]]);
	con("5V_SYS","U4.1","U4.3","D1.1","C1.1");
	// VBUS_SENSE。
	tr("VBUS_SENSE","F.Cu",[[2.75,9.45],[3.6,9.45]]);con("VBUS_SENSE","R9.2","R10.1");
	const RM=JSON.parse(JSON.stringify(M,(k,v)=>k==="net"&&v==="GND"?"NC":v)),r=routeModel(RM,null,0,null,false,{generic:true,usbInternalLinks:true,noInner:true,fixed:{tracks:T,vias:V,connect:C}}),v=r.validation;
	const bad=CHECKS.filter(k=>v[k]?.length),len=n=>r.tracks.filter(t=>t.net===n).reduce((s,t)=>s+Math.hypot(t.a[0]-t.b[0],t.a[1]-t.b[1]),0);
	const ov=[];for(let i=0;i<M.components.length;i++)for(let j=i+1;j<M.components.length;j++){const a=courtyard(M.components[i]),b=courtyard(M.components[j]);if(Math.min(a[2],b[2])-Math.max(a[0],b[0])>1e-6&&Math.min(a[3],b[3])-Math.max(a[1],b[1])>1e-6)ov.push(M.components[i].ref+"-"+M.components[j].ref)}
	const row={step:out,input:inDir,incomplete:Object.keys(v.incomplete),bad,courtyardOverlaps:ov,vias:r.vias.length,lengthMm:+r.tracks.reduce((s,t)=>s+Math.hypot(t.a[0]-t.b[0],t.a[1]-t.b[1]),0).toFixed(2),usbP:+len("USB_D_P").toFixed(2),usbN:+len("USB_D_N").toFixed(2),bottom:+Math.max(...M.components.map(c=>courtyard(c)[3])).toFixed(2)};
	console.log(JSON.stringify(row));for(const k of bad)console.log(k,JSON.stringify(v[k]).slice(0,800));
	writeCandidate({t:{model:M},r,row:{...row,note:"step28: 利用者スケッチ案（U5左下270°、U4中央180°、D1右端縦）を手配置・手配線。GNDは結線なし。"}},path.join(__dirname,out));
	gridImages(path.join(__dirname,out));
}
main();
