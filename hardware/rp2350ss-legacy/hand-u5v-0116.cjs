// 0116 step32: 利用者スケッチ（U5縦置き、R3/R4縦積み、C1右下）。配置・配線を座標で直接指定する。
// 使い方: node hand-u5v-0116.cjs 入力ディレクトリ 出力ディレクトリ
const fs=require("node:fs"),path=require("node:path");
const {routeModel}=require("./route-rgb-draft.cjs"),{writeCandidate}=require("./u1-port-clear-0116.cjs"),{gridImages}=require("./grid-overlay-0116.cjs"),{courtyard}=require("./port-gap-0116.cjs");
const CHECKS=["shorts","clearanceViolations","viaSpacing","viaInPad","keepoutViolations","outside"];
function main(){
	const [inDir,out]=process.argv.slice(2),M=JSON.parse(fs.readFileSync(path.join(__dirname,inDir,"pcb-14.8-rgb-model.json"),"utf8")),by=Object.fromEntries(M.components.map(c=>[c.ref,c]));
	const put=(r,x,y,a)=>{by[r].x=x;by[r].y=y;by[r].a=a};
	// 配置（手指定）。step32: 利用者スケッチ（U5縦置き）。U5(a=0)は左列 1/2/3 = D+/GND/D−、右列 6/5/4 = D+/VBUS/D−。
	// 横一列は幅10.3 mm > 10.16 mmで入らないため、R3(D+)の下にR4(D−)を縦に積む。C1はU4.3/D1の下へ（C1.1が左）。
	put("R10",2.75,8.95,90);put("R9",3.6,8.95,270);put("C3",4.45,8.95,270);put("R2",5.8,8.95,270);put("R1",9.15,8.45,0);
	put("U5",4.02,11.45,0);put("R3",6.12,10.75,270);put("R4",6.12,12.55,270);put("U4",8.78,10.6,90);put("D1",11.43,10.15,90);put("C1",11.13,12.85,0);
	const T=[],V=[],C=[];
	const tr=(net,layer,pts)=>{for(let i=1;i<pts.length;i++)T.push({net,layer,a:pts[i-1],b:pts[i],width:.09,kind:"hand"})};
	const via=(net,x,y)=>V.push({net,c:[x,y],size:.45,drill:.2,kind:"hand"});
	const con=(net,...p)=>{for(let i=1;i<p.length;i++)C.push([net,p[0],p[i]])};
	// USB_D_P: B6を真下にA6のvia(6.65,8.9)を経てR3.1へ斜めに入り、R3.1→U5.6を横線で接続。A6はパッド直下のviaからB.Cuで合流。
	tr("USB_D_P","F.Cu",[[6.65,7.32],[6.65,9.85],[6.35,10.15]]);tr("USB_D_P","F.Cu",[[6.12,10.35],[5.07,10.35]]);
	tr("USB_D_P","F.Cu",[[7.65,7.32],[7.65,8.15]]);via("USB_D_P",7.65,8.15);tr("USB_D_P","B.Cu",[[7.65,8.15],[6.9,8.9],[6.65,8.9]]);via("USB_D_P",6.65,8.9);
	con("USB_D_P","J1.B6","J1.A6","R3.1","U5.6","U5.1");
	// USB_DP（R3.2出力）: R3とR4に挟まれるため右のvia(6.8,11.25)で逃がす（以降の配線は後段）。
	tr("USB_DP","F.Cu",[[6.12,11.25],[6.8,11.25]]);via("USB_DP",6.8,11.25);
	// USB_D_N: A7/B7を(7.3,9.05)で合流し、x=7.3を下りてR4.1を通り、U5.4へ右から入る。
	tr("USB_D_N","F.Cu",[[7.15,7.32],[7.15,8.9],[7.3,9.05]]);tr("USB_D_N","F.Cu",[[8.15,7.32],[8.15,8.2],[7.3,9.05]]);
	tr("USB_D_N","F.Cu",[[7.3,9.05],[7.3,11.75],[6.85,12.2],[5.07,12.2]]);
	con("USB_D_N","J1.A7","J1.B7","R4.1","U5.4","U5.3");
	tr("CC1","F.Cu",[[8.65,7.32],[8.65,8.45]]);con("CC1","J1.A5","R1.1");
	tr("CC2","F.Cu",[[5.65,7.32],[5.65,8],[5.8,8.15],[5.8,8.45]]);con("CC2","J1.B5","R2.1");
	// USB_VBUS 左: A9B4→C3.1/R9.1、縦線をC3とR2の間のvia(5.1,9.6)へ。
	tr("USB_VBUS","F.Cu",[[5,7.32],[5,9.5],[5.1,9.6]]);tr("USB_VBUS","F.Cu",[[5,8.45],[3.6,8.45]]);via("USB_VBUS",5.1,9.6);
	// USB_VBUS U5.5（右列中央）: U5本体中央のvia(4.02,11.45)へ引き込む（ファンイン）。
	tr("USB_VBUS","F.Cu",[[5.07,11.45],[4.02,11.45]]);via("USB_VBUS",4.02,11.45);
	// USB_VBUS 右: A4B9→D1.2。U4.4右上のvia(10.35,8.85)からもD1.2へ。
	tr("USB_VBUS","F.Cu",[[9.8,7.32],[9.8,7.6],[10.6,8.4],[10.9,8.4]]);
	via("USB_VBUS",10.35,8.85);tr("USB_VBUS","F.Cu",[[10.35,8.85],[10.9,8.85]]);
	// USB_VBUS B.Cu: 左via→本体中央via→右via。
	tr("USB_VBUS","B.Cu",[[5.1,9.6],[5.1,10.37],[4.02,11.45]]);tr("USB_VBUS","B.Cu",[[4.02,11.45],[5.6,11.45],[8.2,8.85],[10.35,8.85]]);
	con("USB_VBUS","J1.A4B9","D1.2","U5.5","J1.A9B4","C3.1","R9.1");C.push(["USB_VBUS","J1.A4B9","J1.A9B4"]);
	// 5V_SYS: U4.1/U4.3をパッド列の下で結び、U4.3→D1.1、U4.3→C1.1（右下）。
	tr("5V_SYS","F.Cu",[[7.83,11.65],[7.83,12],[8.13,12.3],[9.43,12.3],[9.73,12]]);
	tr("5V_SYS","F.Cu",[[9.73,11.65],[10.75,11.65]]);tr("5V_SYS","F.Cu",[[9.73,11.65],[9.73,12.25],[10.1,12.62]]);
	con("5V_SYS","U4.1","U4.3","D1.1","C1.1");
	tr("VBUS_SENSE","F.Cu",[[2.75,9.45],[3.6,9.45]]);con("VBUS_SENSE","R9.2","R10.1");
	const RM=JSON.parse(JSON.stringify(M,(k,v)=>k==="net"&&v==="GND"?"NC":v)),r=routeModel(RM,null,0,null,false,{generic:true,usbInternalLinks:true,noInner:true,fixed:{tracks:T,vias:V,connect:C}}),v=r.validation;
	const bad=CHECKS.filter(k=>v[k]?.length),len=n=>r.tracks.filter(t=>t.net===n).reduce((s,t)=>s+Math.hypot(t.a[0]-t.b[0],t.a[1]-t.b[1]),0);
	const cyd=c=>{const b=courtyard(c);if(!["U4","U5"].includes(c.ref))return b;return c.a%180===90?[b[0]+.1,b[1],b[2]-.1,b[3]]:[b[0],b[1]+.1,b[2],b[3]-.1]};const ov=[];for(let i=0;i<M.components.length;i++)for(let j=i+1;j<M.components.length;j++){const a=cyd(M.components[i]),b=cyd(M.components[j]);if(Math.min(a[2],b[2])-Math.max(a[0],b[0])>1e-6&&Math.min(a[3],b[3])-Math.max(a[1],b[1])>1e-6)ov.push(M.components[i].ref+"-"+M.components[j].ref)}
	const row={step:out,input:inDir,incomplete:Object.keys(v.incomplete),bad,courtyardOverlaps:ov,vias:r.vias.length,lengthMm:+r.tracks.reduce((s,t)=>s+Math.hypot(t.a[0]-t.b[0],t.a[1]-t.b[1]),0).toFixed(2),usbP:+len("USB_D_P").toFixed(2),usbN:+len("USB_D_N").toFixed(2),bottom:+Math.max(...M.components.map(c=>courtyard(c)[3])).toFixed(2)};
	console.log(JSON.stringify(row));for(const k of bad)console.log(k,JSON.stringify(v[k]).slice(0,800));
	writeCandidate({t:{model:M},r,row:{...row,note:"step32: U5縦置き、R3/R4縦積み、C1右下。GNDは結線なし。"}},path.join(__dirname,out));
	gridImages(path.join(__dirname,out));
}
main();
