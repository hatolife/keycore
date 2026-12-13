// 0116 step29: 案B。R4・U5・R3・U4・D1を横一列（U5/U4のコートヤード長手方向余白0.15 mm）、C1はU4の下。配置・配線を座標で直接指定する。
// 使い方: node hand-u5left-0116.cjs 入力ディレクトリ 出力ディレクトリ
const fs=require("node:fs"),path=require("node:path");
const {routeModel}=require("./route-rgb-draft.cjs"),{writeCandidate}=require("./u1-port-clear-0116.cjs"),{gridImages}=require("./grid-overlay-0116.cjs"),{courtyard}=require("./port-gap-0116.cjs");
const CHECKS=["shorts","clearanceViolations","viaSpacing","viaInPad","keepoutViolations","outside"];
function main(){
	const [inDir,out]=process.argv.slice(2),M=JSON.parse(fs.readFileSync(path.join(__dirname,inDir,"pcb-14.8-rgb-model.json"),"utf8")),by=Object.fromEntries(M.components.map(c=>[c.ref,c]));
	const put=(r,x,y,a)=>{by[r].x=x;by[r].y=y;by[r].a=a};
	// 配置（手指定）。案B: R4・U5・R3・U4・D1を横一列。U5/U4（SOT-23）は本体長手方向のコートヤード余白を0.25→0.15 mmとして詰める。
	put("R10",2.75,8.95,90);put("R9",3.6,8.95,270);put("C3",4.45,8.95,270);put("R2",5.8,8.95,270);put("R1",9.15,8.45,0);
	put("R4",2.72,10.85,270);put("U5",4.74,11.65,270);put("R3",6.76,10.8,270);put("U4",8.78,10.6,90);put("D1",11.43,10.15,90);put("C1",8.78,12.9,180);
	const T=[],V=[],C=[];
	const tr=(net,layer,pts)=>{for(let i=1;i<pts.length;i++)T.push({net,layer,a:pts[i-1],b:pts[i],width:.09,kind:"hand"})};
	const via=(net,x,y)=>V.push({net,c:[x,y],size:.45,drill:.2,kind:"hand"});
	const con=(net,...p)=>{for(let i=1;i<p.length;i++)C.push([net,p[0],p[i]])};
	// USB_D_P: B6を真下にR3.1へ。A6はパッド直下のviaからB.CuでB6の縦線へ合流。U5.1はR3.1と横線で接続（U5.1パッド上を通過）。
	// 蛇行（配線長調整）: 列中心x0から左右xL〜xRへ振る。行間0.24 mm、折り返しは45°の面取り0.08 mm。
	const meander=(x0,xL,xR,rows)=>{const c=.08,p=[];let dir=-1;for(let i=0;i<rows.length;i++){const y=rows[i],last=i===rows.length-1;
		if(i===0)p.push([x0,y-c],[x0+dir*c,y]);
		const xe=last?x0:(dir<0?xL:xR);p.push([xe-dir*(last?-c:c),y]);
		if(last){p.push([x0,y+c])}else{p.push([xe,y+c],[xe,rows[i+1]-c],[xe-dir*c,rows[i+1]])}dir=-dir}return p};
	const UP=+(process.env.MUP||4),LO=+(process.env.MLO||4);
	tr("USB_D_P","F.Cu",[[6.65,7.32],...meander(6.65,6.25,6.96,Array.from({length:UP},(_,i)=>+(8.05+i*.24).toFixed(2))),[6.65,8.9]]);
	tr("USB_D_P","F.Cu",[[6.65,8.9],...meander(6.65,6.25,7.11,Array.from({length:LO},(_,i)=>+(9.14+i*.24).toFixed(2))),[6.65,10.3]]);
	tr("USB_D_P","F.Cu",[[7.65,7.32],[7.65,8.15]]);via("USB_D_P",7.65,8.15);tr("USB_D_P","B.Cu",[[7.65,8.15],[6.9,8.9],[6.65,8.9]]);via("USB_D_P",6.65,8.9);
	tr("USB_D_P","F.Cu",[[5.69,10.4],[6.76,10.4]]);
	con("USB_D_P","J1.B6","J1.A6","R3.1","U5.1","U5.6");
	// USB_D_N: A7/B7を(7.3,9.05)で合流し、R3とU4の間(x=7.3)を下りて、U5本体下(y=11.85)を左へ通り、U5.5のviaを上側(y=11.35)へ迂回してU5.4へ上から入る。U5.3→R4.1。
	tr("USB_D_N","F.Cu",[[7.15,7.32],[7.15,8.9],[7.3,9.05]]);tr("USB_D_N","F.Cu",[[8.15,7.32],[8.15,8.2],[7.3,9.05]]);
	tr("USB_D_N","F.Cu",[[7.3,9.05],[7.3,11.6],[7.05,11.85],[5.6,11.85],[5.1,11.35],[4.38,11.35],[3.79,11.94],[3.79,12.3]]);
	tr("USB_D_N","F.Cu",[[3.79,10.4],[2.72,10.4]]);
	con("USB_D_N","J1.A7","J1.B7","U5.4","U5.3","R4.1");
	// CC1/CC2。
	tr("CC1","F.Cu",[[8.65,7.32],[8.65,8.45]]);con("CC1","J1.A5","R1.1");
	tr("CC2","F.Cu",[[5.65,7.32],[5.65,8],[5.8,8.15],[5.8,8.45]]);con("CC2","J1.B5","R2.1");
	// USB_VBUS 左: A9B4→C3.1/R9.1、縦線をC3とR2の間のvia(5.1,9.6)へ。
	tr("USB_VBUS","F.Cu",[[5,7.32],[5,9.5],[5.1,9.6]]);tr("USB_VBUS","F.Cu",[[5,8.45],[3.6,8.45]]);via("USB_VBUS",5.1,9.6);
	// USB_VBUS U5.5: U5本体下へ引き込むvia(4.74,11.75)（ファンイン）。
	tr("USB_VBUS","F.Cu",[[4.74,12.7],[4.74,11.75]]);via("USB_VBUS",4.74,11.75);
	// USB_VBUS 右: A4B9→D1.2。U4.4右上のvia(10.35,8.85)からもD1.2へ。
	tr("USB_VBUS","F.Cu",[[9.8,7.32],[9.8,7.6],[10.6,8.4],[10.9,8.4]]);
	via("USB_VBUS",10.35,8.85);tr("USB_VBUS","F.Cu",[[10.35,8.85],[10.9,8.85]]);
	// USB_VBUS B.Cu: 左via→U5.5のvia→右via。
	tr("USB_VBUS","B.Cu",[[5.1,9.6],[5.1,11.39],[4.74,11.75]]);tr("USB_VBUS","B.Cu",[[4.74,11.75],[5.3,11.75],[8.2,8.85],[10.35,8.85]]);
	con("USB_VBUS","J1.A4B9","D1.2","U5.5","J1.A9B4","C3.1","R9.1");C.push(["USB_VBUS","J1.A4B9","J1.A9B4"]);
	// 5V_SYS: U4下段のU4.1/U4.3をパッド列の下(y=12.3)で結び、U4.3→D1.1は右へ直線、U4.3→C1.1は下へ直線。
	tr("5V_SYS","F.Cu",[[7.83,11.65],[7.83,12],[8.13,12.3],[9.43,12.3],[9.73,12]]);
	tr("5V_SYS","F.Cu",[[9.73,11.65],[10.75,11.65]]);tr("5V_SYS","F.Cu",[[9.73,11.65],[9.73,12.9]]);
	con("5V_SYS","U4.1","U4.3","D1.1","C1.1");
	// VBUS_SENSE。
	tr("VBUS_SENSE","F.Cu",[[2.75,9.45],[3.6,9.45]]);con("VBUS_SENSE","R9.2","R10.1");
	const RM=JSON.parse(JSON.stringify(M,(k,v)=>k==="net"&&v==="GND"?"NC":v)),r=routeModel(RM,null,0,null,false,{generic:true,usbInternalLinks:true,noInner:true,fixed:{tracks:T,vias:V,connect:C}}),v=r.validation;
	const bad=CHECKS.filter(k=>v[k]?.length),len=n=>r.tracks.filter(t=>t.net===n).reduce((s,t)=>s+Math.hypot(t.a[0]-t.b[0],t.a[1]-t.b[1]),0);
	const cyd=c=>{const b=courtyard(c);return ["U4","U5"].includes(c.ref)?[b[0]+.1,b[1],b[2]-.1,b[3]]:b};const ov=[];for(let i=0;i<M.components.length;i++)for(let j=i+1;j<M.components.length;j++){const a=cyd(M.components[i]),b=cyd(M.components[j]);if(Math.min(a[2],b[2])-Math.max(a[0],b[0])>1e-6&&Math.min(a[3],b[3])-Math.max(a[1],b[1])>1e-6)ov.push(M.components[i].ref+"-"+M.components[j].ref)}
	const row={step:out,input:inDir,incomplete:Object.keys(v.incomplete),bad,courtyardOverlaps:ov,vias:r.vias.length,lengthMm:+r.tracks.reduce((s,t)=>s+Math.hypot(t.a[0]-t.b[0],t.a[1]-t.b[1]),0).toFixed(2),usbP:+len("USB_D_P").toFixed(2),usbN:+len("USB_D_N").toFixed(2),bottom:+Math.max(...M.components.map(c=>courtyard(c)[3])).toFixed(2)};
	console.log(JSON.stringify(row));for(const k of bad)console.log(k,JSON.stringify(v[k]).slice(0,800));
	writeCandidate({t:{model:M},r,row:{...row,note:"step29: 案B（R4・U5・R3・U4・D1横一列、SOT-23長手余白0.15 mm）を手配置・手配線。GNDは結線なし。"}},path.join(__dirname,out));
	gridImages(path.join(__dirname,out));
}
main();
