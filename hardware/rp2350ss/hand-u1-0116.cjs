// 0116 step35: step34にU1(RP2350)を追加する。環境変数V=1: 元位置(7.4,25.51,-45°)、V=2: 傾きのまま上(7.4,20.43,-45°)、V=3: 90°で上に詰める(7.4,18.5,90°)、V=4: 案3を右に90°回した0°(7.4,18.05,0°)。配置・配線を座標で直接指定する。
// 使い方: node V=1|2|3|4 node hand-u1-0116.cjs 入力ディレクトリ 出力ディレクトリ
const fs=require("node:fs"),path=require("node:path");
const {routeModel}=require("./route-rgb-draft.cjs"),{writeCandidate}=require("./u1-port-clear-0116.cjs"),{gridImages}=require("./grid-overlay-0116.cjs"),{courtyard}=require("./port-gap-0116.cjs");
const CHECKS=["shorts","clearanceViolations","viaSpacing","viaInPad","keepoutViolations","outside"];
function main(){
	const [inDir,out]=process.argv.slice(2),M=JSON.parse(fs.readFileSync(path.join(__dirname,inDir,"pcb-14.8-rgb-model.json"),"utf8")),by=Object.fromEntries(M.components.map(c=>[c.ref,c]));
	// 追加部品はベースラインモデルから取り込む。J2/J3は従来の固定位置のまま。
	const BASE=JSON.parse(fs.readFileSync(path.join(__dirname,"0115-baseline-model.json"),"utf8"));
	for(const r of ["J2","J3","C2","U1"]){const c=JSON.parse(JSON.stringify(BASE.components.find(c=>c.ref===r)));M.components.push(c);by[r]=c}
	const put=(r,x,y,a)=>{by[r].x=x;by[r].y=y;by[r].a=a};
	// 配置（手指定）。step31: U5を180°回転（上段 6/5/4 = D+/VBUS/D−、下段 1/2/3 = D+/GND/D−）。R3(D+)を左、R4(D−)を右に入れ替える。
	put("R10",2.75,8.95,90);put("R9",3.6,8.95,270);put("C3",4.45,8.95,270);put("R2",5.8,8.95,270);put("R1",9.15,8.45,0);
	put("R3",2.72,10.85,270);put("U5",4.74,11.65,90);put("R4",6.76,10.8,270);put("U4",8.78,10.6,90);put("D1",11.43,10.15,90);put("C1",11.13,12.85,0);
	put("C2",8.43,12.9,0);
	const VAR=+(process.env.V||1),U1P={1:[7.4,25.51,-45],2:[7.4,20.43,-45],3:[7.4,18.5,90],4:[7.4,18.05,0]}[VAR];put("U1",...U1P);
	const T=[],V=[],C=[];
	const tr=(net,layer,pts)=>{for(let i=1;i<pts.length;i++)T.push({net,layer,a:pts[i-1],b:pts[i],width:.09,kind:"hand"})};
	const via=(net,x,y)=>V.push({net,c:[x,y],size:.45,drill:.2,kind:"hand"});
	const con=(net,...p)=>{for(let i=1;i<p.length;i++)C.push([net,p[0],p[i]])};
	// USB_D_P: B6を真下に下り、U5上段とC3/R2列の間(y=9.92)を左へ通ってU5.6へ上から入り、U5.6→R3.1。A6はパッド直下のviaからB.CuでB6縦線へ合流。
	// R2.2下端(9.75)とU5上段パッド上端(10.1)の間 y=9.92 を通す。R4.1パッドを避けるためA6のvia直下で x=6.3 へ寄せる。
	tr("USB_D_P","F.Cu",[[6.65,7.32],[6.65,8.9],[6.3,9.25],[6.3,9.77],[6.15,9.92],[3.94,9.92],[3.79,10.07],[3.79,10.4]]);tr("USB_D_P","F.Cu",[[3.79,10.4],[2.72,10.4]]);
	tr("USB_D_P","F.Cu",[[7.65,7.32],[7.65,8.15]]);via("USB_D_P",7.65,8.15);tr("USB_D_P","B.Cu",[[7.65,8.15],[6.9,8.9],[6.65,8.9]]);via("USB_D_P",6.65,8.9);
	con("USB_D_P","J1.B6","J1.A6","U5.6","U5.1","R3.1");
	// USB_D_N: A7/B7を(7.3,9.05)で合流し、x=7.3を下りて早めに斜めにR4.1へ入り（3V3の縦線を空ける）、U5.4へ右から入る。
	tr("USB_D_N","F.Cu",[[7.15,7.32],[7.15,8.9],[7.3,9.05]]);tr("USB_D_N","F.Cu",[[8.15,7.32],[8.15,8.2],[7.3,9.05]]);
	tr("USB_D_N","F.Cu",[[7.3,9.05],[7.3,9.6],[6.8,10.1],[6.5,10.4],[5.69,10.4]]);
	con("USB_D_N","J1.A7","J1.B7","U5.4","U5.3","R4.1");
	tr("CC1","F.Cu",[[8.65,7.32],[8.65,8.45]]);con("CC1","J1.A5","R1.1");
	tr("CC2","F.Cu",[[5.65,7.32],[5.65,8],[5.8,8.15],[5.8,8.45]]);con("CC2","J1.B5","R2.1");
	// USB_VBUS 左: A9B4→C3.1/R9.1、縦線をC3とR2の間のvia(5.1,9.45)へ（D+の横線を避けて上げる）。
	tr("USB_VBUS","F.Cu",[[5,7.32],[5,9.35],[5.1,9.45]]);tr("USB_VBUS","F.Cu",[[5,8.45],[3.6,8.45]]);via("USB_VBUS",5.1,9.45);
	// USB_VBUS U5.5（上段中央）: U5本体下のvia(4.74,11.65)へ引き込む（ファンイン）。
	tr("USB_VBUS","F.Cu",[[4.74,10.6],[4.74,11.65]]);via("USB_VBUS",4.74,11.65);
	// USB_VBUS 右: A4B9→D1.2。U4.4右上のvia(10.35,8.85)からもD1.2へ。
	tr("USB_VBUS","F.Cu",[[9.8,7.32],[9.8,7.6],[10.6,8.4],[10.9,8.4]]);
	via("USB_VBUS",10.35,8.85);tr("USB_VBUS","F.Cu",[[10.35,8.85],[10.9,8.85]]);
	// USB_VBUS B.Cu: 左via→本体下via→右via。
	tr("USB_VBUS","B.Cu",[[5.1,9.45],[5.1,11.29],[4.74,11.65]]);tr("USB_VBUS","B.Cu",[[4.74,11.65],[5.4,11.65],[8.2,8.85],[10.35,8.85]]);
	con("USB_VBUS","J1.A4B9","D1.2","U5.5","J1.A9B4","C3.1","R9.1");C.push(["USB_VBUS","J1.A4B9","J1.A9B4"]);
	// 5V_SYS: U4.1/U4.3をパッド列の下で結び、U4.3→D1.1、U4.3→C1.1（右下）。
	tr("5V_SYS","F.Cu",[[7.83,11.65],[7.83,12],[8.13,12.3],[9.43,12.3],[9.73,12]]);
	tr("5V_SYS","F.Cu",[[9.73,11.65],[10.75,11.65]]);tr("5V_SYS","F.Cu",[[9.73,11.65],[9.73,12.25],[10.1,12.62]]);
	con("5V_SYS","U4.1","U4.3","D1.1","C1.1");
	// 3V3: U4.5左下からx=7.3（R4とU4の間）を下り、U4下のC2.1へ。
	tr("3V3","F.Cu",[[7.6,9.95],[7.3,10.25],[7.3,12.45],[7.45,12.6]]);con("3V3","U4.5","C2.1");
	// 5V_SYS→J3.1: D1.1右端から上へ、D1.2の右を通ってJ3.1へ。
	tr("5V_SYS","F.Cu",[[12.1,11.55],[12.4,11.25],[12.4,10.3],[13.2,9.5]]);con("5V_SYS","D1.1","J3.1");
	// USB_DP/USB_DM: R3.2/R4.2→U1.52/U1.51。
	if(VAR===4){
		// U1 0°: 上辺中央にDP(52, x=7.8)・DM(51, x=8.2)。DMはy=13.7を東へ、DPはy=14.0を東へ通り、それぞれ上からパッドへ入る（交差なし）。
		const yt=U1P[1]-3.875;
		tr("USB_DP","F.Cu",[[2.72,11.3],[2.72,13.7],[3.02,14],[7.65,14],[7.8,14.15],[7.8,yt+.15]]);
		tr("USB_DM","F.Cu",[[6.76,11.3],[6.76,13.4],[7.06,13.7],[7.9,13.7],[8.2,14],[8.2,yt+.15]]);
	}else if(VAR===3){
		// U1 90°: 左辺にDM(51)・DP(52)。DPはR3.2から左端x=2.72を真下へ、DMはU5の下(y=13.7)を左へ通りx=3.15を下りる。
		const yD=U1P[1]-.8,yP=U1P[1]-.4;
		tr("USB_DP","F.Cu",[[2.72,11.3],[2.72,yP-.3],[3.02,yP],[3.7,yP]]);
		tr("USB_DM","F.Cu",[[6.76,11.3],[6.76,13.4],[6.46,13.7],[3.45,13.7],[3.15,14],[3.15,yD-.3],[3.45,yD],[3.7,yD]]);
	}else{
		// U1 -45°: 右上の辺にDP(52)・DM(51)。パッド先端から法線方向へ0.2出て北へ上がり、DMはy=13.7、DPはy=14.0で西へ。
		const cy=U1P[1],tp=[10.42,cy-2.457],tm=[10.71,cy-2.174];
		tr("USB_DP","F.Cu",[[2.72,11.3],[2.72,13.7],[3.02,14],[10.32,14],[10.62,14.3],[10.62,tp[1]-.2],tp]);
		tr("USB_DM","F.Cu",[[6.76,11.3],[6.76,13.4],[7.06,13.7],[10.61,13.7],[10.91,14],[10.91,tm[1]-.2],tm]);
	}
	con("USB_DP","R3.2","U1.52");con("USB_DM","R4.2","U1.51");
	tr("VBUS_SENSE","F.Cu",[[2.75,9.45],[3.6,9.45]]);con("VBUS_SENSE","R9.2","R10.1");
	tr("VBUS_SENSE","F.Cu",[[2.75,9.45],[3.6,9.45]]);con("VBUS_SENSE","R9.2","R10.1");
	const RM=JSON.parse(JSON.stringify(M,(k,v)=>k==="net"&&v==="GND"?"NC":v));
	// J2.16/J3.16(3V3)は後段（U1周辺）で結線するため、今回は自動配線の対象外にする。
	for(const c of RM.components.filter(c=>["J2","J3"].includes(c.ref)))for(const q of c.pads)if(q.net==="3V3")q.net="NC";
	// U1はUSB_DP/USB_DM以外を今回は結線しない（VBUS_SENSE・3V3等は後段）。
	for(const q of RM.components.find(c=>c.ref==="U1").pads)if(!["USB_DP","USB_DM"].includes(q.net))q.net="NC";
	const r=routeModel(RM,null,0,null,false,{generic:true,usbInternalLinks:true,noInner:true,fixed:{tracks:T,vias:V,connect:C}}),v=r.validation;
	const bad=CHECKS.filter(k=>v[k]?.length),len=n=>r.tracks.filter(t=>t.net===n).reduce((s,t)=>s+Math.hypot(t.a[0]-t.b[0],t.a[1]-t.b[1]),0);
	const cyd=c=>{const b=courtyard(c);return ["U4","U5"].includes(c.ref)?[b[0]+.1,b[1],b[2]-.1,b[3]]:b};const ov=[];const CA=M.components.filter(c=>c.area);for(let i=0;i<CA.length;i++)for(let j=i+1;j<CA.length;j++){const a=cyd(CA[i]),b=cyd(CA[j]);if(Math.min(a[2],b[2])-Math.max(a[0],b[0])>1e-6&&Math.min(a[3],b[3])-Math.max(a[1],b[1])>1e-6)ov.push(CA[i].ref+"-"+CA[j].ref)}
	const row={step:out,input:inDir,incomplete:Object.keys(v.incomplete),bad,courtyardOverlaps:ov,vias:r.vias.length,lengthMm:+r.tracks.reduce((s,t)=>s+Math.hypot(t.a[0]-t.b[0],t.a[1]-t.b[1]),0).toFixed(2),usbP:+len("USB_D_P").toFixed(2),usbN:+len("USB_D_N").toFixed(2),bottom:+Math.max(...M.components.filter(c=>c.area).map(c=>courtyard(c)[3])).toFixed(2)};
	console.log(JSON.stringify(row));for(const k of bad)console.log(k,JSON.stringify(v[k]).slice(0,800));
	writeCandidate({t:{model:M},r,row:{...row,note:"step35: U1追加（V="+VAR+"）、USB_DP/USB_DMを配線。GNDは結線なし。"}},path.join(__dirname,out));
	gridImages(path.join(__dirname,out));
}
main();
