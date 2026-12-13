// 0116 step43: step42(①)/step40(④)の配置で、配置済み部品のネットをすべて手配線する（GNDは結線なし、J2/J3と単独ピンのネットは対象外）。
// 使い方: V=1|4 [NOIMG=1] node hand-full-0116.cjs 入力ディレクトリ 出力ディレクトリ
const fs=require("node:fs"),path=require("node:path");
const {routeModel}=require("./route-rgb-draft.cjs"),{writeCandidate}=require("./u1-port-clear-0116.cjs"),{gridImages}=require("./grid-overlay-0116.cjs"),{courtyard}=require("./port-gap-0116.cjs");
const CHECKS=["shorts","clearanceViolations","viaSpacing","viaInPad","keepoutViolations","outside"];
function main(){
	const [inDir,out]=process.argv.slice(2),M=JSON.parse(fs.readFileSync(path.join(__dirname,inDir,"pcb-14.8-rgb-model.json"),"utf8")),by=Object.fromEntries(M.components.map(c=>[c.ref,c]));
	// 追加部品はベースラインモデルから取り込む。J2/J3は当面無視（取り込まない）。
	const G3=["U2","C17","R11","U3","C19","C20","C21","R12","R13","R5","C4","C7","C10","C11","C12","C13","C14","C15"];
	const BASE=JSON.parse(fs.readFileSync(path.join(__dirname,"0115-baseline-model.json"),"utf8"));
	const G4=["L1","C5","C6","C16","C18","C24","X1","C22","C23","R14","C8","C9","R6","R7","R15"];
	for(const r of ["C2","U1",...G3,...G4]){const c=JSON.parse(JSON.stringify(BASE.components.find(c=>c.ref===r)));M.components.push(c);by[r]=c}
	// step43: コートヤードの余白を全部品0.1 mm（パッドと本体の外形の大きい方から）にそろえる。R/Cは元から0.1、U4/U5・U1・U2・X1等は0.15〜0.3 mmと大きかった。
	for(const c of M.components){if(!c.area)continue;let x=0,y=0;for(const q of c.pads){x=Math.max(x,Math.abs(q.x)+q.w/2);y=Math.max(y,Math.abs(q.y)+q.h/2)}if(c.body){x=Math.max(x,c.body[2],-c.body[0]);y=Math.max(y,c.body[3],-c.body[1])}
		const r=v=>Math.round(v*1000)/1000;c.area=[-r(x+.1),-r(y+.1),r(x+.1),r(y+.1)]}
	const put=(r,x,y,a)=>{by[r].x=x;by[r].y=y;by[r].a=a};
	// 配置（手指定）。step31: U5を180°回転（上段 6/5/4 = D+/VBUS/D−、下段 1/2/3 = D+/GND/D−）。R3(D+)を左、R4(D−)を右に入れ替える。
	put("R10",2.75,8.95,90);put("R9",3.6,8.95,270);put("C3",4.45,8.95,270);put("R2",5.8,8.95,270);put("R1",9.15,8.45,0);
	put("R3",2.72,11.3,270);put("U5",4.74,11.65,90);put("R4",6.76,10.8,270);put("U4",8.78,10.6,90);put("D1",11.43,10.15,90);put("C1",11.13,12.85,0);
	put("C2",8.43,12.9,0);
	const VAR=+(process.env.V||1);if(![1,3,4].includes(VAR))throw Error("V=1|3|4");const U1P={1:[7.4,25.51,-45],3:[7.4,25.51,90],4:[7.4,25.51,0]}[VAR];put("U1",...U1P);
	// U1局所座標(lx,ly,局所角la)で置く。world = U1中心 + rot(lx,ly,U1角)、角 = U1角 + la。
	const rot=(x,y,a)=>{const t=-a*Math.PI/180;return [x*Math.cos(t)-y*Math.sin(t),x*Math.sin(t)+y*Math.cos(t)]};
	const L=(r,lx,ly,la)=>{const v=rot(lx,ly,U1P[2]);put(r,U1P[0]+v[0],U1P[1]+v[1],U1P[2]+la)};
	const G3R=require("./gen3-route-0116.cjs");G3R.place(VAR,put,L);const STEP=VAR===1?43:43;require("./gen4-place-0116.cjs").place(VAR,put,L,STEP);process.env.U2A0=VAR===4&&process.env.U2A0!=="0"?"1":"";const E=process.env;E.L1R=E.U2A0&&E.C39!=="0"&&E.NOR6!=="0"&&E.L1R!=="0"&&E.UP!=="0"?"1":"";E.FANIN=E.L1R&&E.FANIN!=="0"?"1":"";E.LOW=E.FANIN&&E.LOW!=="0"?"1":"";E.PO=E.LOW&&E.PO!=="0"?"1":"";E.P2=E.PO&&E.P2!=="0"?"1":"";E.P3=E.P2&&E.P3!=="0"?"1":"";E.P4=E.P3&&E.P4!=="0"?"1":"";E.P5=E.P4&&E.P5!=="0"?"1":"";E.P6=E.P5&&E.P6!=="0"?"1":"";E.P7=E.P6&&E.P7!=="0"?"1":"";E.P8=E.P7&&E.P8!=="0"?"1":"";E.P9=E.P8&&E.P9!=="0"?"1":"";E.P10=E.P9&&E.P10!=="0"?"1":"";E.P11=E.P10&&E.P11!=="0"?"1":"";E.P12=E.P11&&E.P12!=="0"?"1":"";E.P13=E.P12&&E.P13!=="0"?"1":"";E.P14=E.P13&&E.P14!=="0"?"1":"";E.P15=E.P14&&E.P15!=="0"?"1":"";E.P16=E.P15&&E.P16!=="0"?"1":"";E.P17=E.P16&&E.P17!=="0"?"1":"";E.P18=E.P17&&E.P18!=="0"?"1":"";E.P19=E.P18&&E.P19!=="0"?"1":"";E.P20=E.P19&&E.P20!=="0"?"1":"";E.P21=E.P20&&E.P21!=="0"?"1":"";E.P22=E.P21&&E.P22!=="0"?"1":"";E.P23=E.P22&&E.P23!=="0"?"1":"";E.P24=E.P23&&E.P24!=="0"?"1":"";E.P25=E.P24&&E.P25!=="0"?"1":"";E.P26=E.P25&&E.P26!=="0"?"1":"";E.P27=E.P26&&E.P27!=="0"?"1":"";E.P28=E.P27&&E.P28!=="0"?"1":"";E.P29=E.P28&&E.P29==="1"?"1":"";if(E.LOW&&E.XT===undefined)E.XT=E.PO?"3":"13c";	// P2: R13/C19/C20/C21/C8の向きとR12の位置を詰める（P2=0で0116-171）。	// PO: 部品をグリッドOまで(y≤35.56)に収める（PO=0で0116-170）。	// X1まわりの既定（C23をX1.3へ・GND viaの場所・C22寄せ）。	// LOW: U1下側の組替え（LOW=0で0116-168）。
	const UPD=E.U2A0?+(E.UP??(E.FANIN?+(E.UPF??1.73):E.L1R?1.35:.9)):0;	// FANIN: DP/DMのviaをU1内側へ入れ、さらに上げる（FANIN=0で0116-167）。	// L1R: L1を0°にしC4/C6/C12/R5/R11を詰め、U1を1.35上げる（L1R=0で0116-165の配置）。
	process.env.UPD=UPD?"1":"";process.env.C39=UPD&&process.env.C39!=="0"?"1":"";	// C39=0でU1.39のパスコン追加（右列の組替え）をしない。	// ④はU2 0°・U1上寄せを既定にする（U2A0=0で270°、UP=0で上寄せなし）。
	if(process.env.U2A0){	// ④のU2を0°にした配置。U2の左下にR11/C17、L1群を1.75上げて空いたL1の下にC4/C14を置く。
		put("U2",5.8,16.1,0);put("R11",3.6,19.3,0);put("C17",2.925,20.65,270);put("C4",10.7,18.45,180);put("C14",10.7,19.25,180);
		if(process.env.UPD){if(E.L1R)put("L1",11.1,16.45,0);else put("L1",11.2,16.65,90);put("C5",10.4,14.35,90);put("C18",11.2,14.35,90);put("C24",12,14.35,90);}	// L1群を0.3右へ寄せ、U2.8の右にC17の場所を空ける（C17の配置はfull-routeのpost）。
		else{put("L1",10.9,16.65,90);put("C5",10.1,14.35,90);put("C18",10.9,14.35,90);put("C24",11.7,14.35,90);}}	// STEP=39/40/41でその時点の配置を再現する。
	// R6（QSPI_SS→FLASH_CSの0 Ω）を廃止し、U2.1・R11.2をQSPI_SSへ直結する（利用者判断。④のC39既定時のみ、NOR6=0で従来どおり）。
	process.env.NOR6=(process.env.C39||VAR===1)&&process.env.NOR6!=="0"?"1":"";	// ①も既定でR6廃止。
	if(process.env.NOR6){M.components=M.components.filter(c=>c.ref!=="R6");delete by.R6;G4.splice(G4.indexOf("R6"),1);for(const [r,n] of [["U2","1"],["R11","2"]])by[r].pads.find(q=>q.n===n).net="QSPI_SS";}
	const T=[],V=[],C=[];
	const tr=(net,layer,pts)=>{for(let i=1;i<pts.length;i++)T.push({net,layer,a:pts[i-1],b:pts[i],width:.09,kind:"hand"})};
	const via=(net,x,y)=>V.push({net,c:[x,y],size:.45,drill:.2,kind:"hand"});
	const con=(net,...p)=>{for(let i=1;i<p.length;i++)C.push([net,p[0],p[i]])};
	// USB_D_P: B6を真下に下り、U5上段とC3/R2列の間(y=9.92)を左へ通ってU5.6へ上から入り、U5.6→R3.1。A6はパッド直下のviaからB.CuでB6縦線へ合流。
	// R2.2下端(9.75)とU5上段パッド上端(10.1)の間 y=9.92 を通す。R4.1パッドを避けるためA6のvia直下で x=6.3 へ寄せる。
	tr("USB_D_P","F.Cu",[[6.65,7.32],[6.65,8.9],[6.3,9.25],[6.3,9.77],[6.15,9.92],[3.94,9.92],[3.79,10.07],[3.79,10.8]]);tr("USB_D_P","F.Cu",[[3.79,10.8],[2.72,10.8]]);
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
	// USB_DP/USB_DM→U1は、U1を下げたため今回は配線しない（U1と第3世代を上へ移動した後に引き直す）。

	// 第3世代の配線（手指定）。
	{const pad=(r,n)=>{const c=by[r],p=c.pads.find(q=>q.n===String(n)),v=rot(p.x,p.y,c.a);return [c.x+v[0],c.y+v[1]]};
	const W=(lx,ly)=>{const v=rot(lx,ly,U1P[2]);return [U1P[0]+v[0],U1P[1]+v[1]]};
	if(process.env.DBG)for(const s of process.env.DBG.split(","))console.error(s,pad(...s.split(".")).map(x=>+x.toFixed(3)));G3R.route(VAR,{tr,via,con,pad,W,C,g4:VAR===1||STEP>=40,x1:VAR===1?2:0,full:true});require("./full-route-0116.cjs").route(VAR,{tr,via,con,pad,W,C});}
	// ④の上寄せ: y>19.05（U2下のQSPI横線より下）の部品・配線をUPDだけ上げる。境界をまたぐ線は縦線なので縮むだけ。
	// R11/C17/C4/C14/R5/C6は移設し、FLASH_CS・VREG_LX・VREG_AVDDは上寄せ後の座標で引き直す（full-routeのpost）。
	if(UPD){const yB=19.05,MV=new Set(["R11","C17","C4","C14","R5","C6"]),RE=new Set(["FLASH_CS","VREG_LX","VREG_AVDD"]),sh=p=>[p[0],p[1]>yB?+(p[1]-UPD).toFixed(4):p[1]];
		for(const c of M.components)if(c.ref!=="J2"&&c.ref!=="J3"&&!MV.has(c.ref)&&c.y>yB)c.y=+(c.y-UPD).toFixed(4);
		const T2=T.filter(t=>!RE.has(t.net)).map(t=>({...t,a:sh(t.a),b:sh(t.b)})),V2=V.filter(v=>!RE.has(v.net)).map(v=>({...v,c:sh(v.c)}));T.length=0;T.push(...T2);V.length=0;V.push(...V2);
		// 右列の組替え: 右列(x≥10.85、y=19.4〜25.6)のF.Cuの3V3を外し、postで引き直す。
		if(process.env.C39){const T3=T.filter(t=>!(t.net==="3V3"&&t.layer==="F.Cu"&&Math.min(t.a[0],t.b[0])>=10.85&&[t.a[1],t.b[1]].every(v=>v>=(process.env.FANIN?19.3:19.4)&&v<=25.6)));T.length=0;T.push(...T3);}
		// FANIN: DP/DMを裏面で北へ抜くため、3V3リング上辺の右半分(x=7.2〜9.6)を外す。
		if(E.FANIN){const yr=+(23.31-UPD).toFixed(4),T4=T.filter(t=>!(t.net==="3V3"&&t.layer==="B.Cu"&&t.a[1]===yr&&t.b[1]===yr&&Math.min(t.a[0],t.b[0])>7.19&&Math.max(t.a[0],t.b[0])<9.61));T.length=0;T.push(...T4);}
		// LOW: X1の下を空け、XOUTを短くするため、水晶・RUNの配線とC9/R7/C20まわりの線を外してpostで引き直す。
		if(E.LOW){const y=v=>+(v-UPD).toFixed(4),eq=(p,q)=>Math.abs(p[0]-q[0])<1e-6&&Math.abs(p[1]-y(q[1]))<1e-6,RN=new Set(["XOUT","XIN","XTAL_OUT","RUN"]);
			const DS=[["3V3","F",[2.45,23.185],[2.45,29.2]],["3V3","F",[2.45,29.2],[2.78,29.53]],["3V3","F",[9.35,33.4],[9,33.75]],["3V3","F",[9,33.75],[8.1,33.75]],["3V3","F",[8.1,33.75],[7.6,34.25]],
				["QSPI_SS","B",[2.75,22.85],[2.75,31.6]],["QSPI_SS","B",[2.75,31.6],[3.25,32.1]],["QSPI_SS","B",[3.25,32.1],[3.65,32.1]],["QSPI_SS","F",[3.65,32.1],[2.925,32.1]],["QSPI_SS","F",[2.925,32.1],[2.925,32.5]]];
			const n0=T.length,T5=T.filter(t=>!RN.has(t.net)&&!DS.some(d=>t.net===d[0]&&t.layer[0]===d[1]&&eq(t.a,d[2])&&eq(t.b,d[3])));if(n0-T5.length!==DS.length+T.filter(t=>RN.has(t.net)).length)throw Error("LOW: 外す線が見つからない");
			T.length=0;T.push(...T5);const V5=V.filter(v=>!RN.has(v.net)&&!(v.net==="QSPI_SS"&&eq(v.c,[3.65,32.1])));V.length=0;V.push(...V5);
			// XT=1: C23をX1.3の右へ寄せるため、C19まわりの3V3（U3上辺へのスタブ・via(9.35,33.4)とその裏面の線）を外し、postで引き直す。
			if((E.XT||"").includes("1")||E.PO){const vv=[9.35,33.4],inBox=q=>q[0]>=9.4&&q[0]<=10.8&&q[1]>=y(33.53)&&q[1]<=y(34.13);
				const T6=T.filter(t=>!(t.net==="3V3"&&(eq(t.a,vv)||eq(t.b,vv)||(inBox(t.a)&&inBox(t.b)))));if(T.length-T6.length!==7)throw Error("XT1: 外す線の数が違う "+(T.length-T6.length));T.length=0;T.push(...T6);
				const V6=V.filter(v=>!(v.net==="3V3"&&eq(v.c,vv)));V.length=0;V.push(...V6);}
			// PO: U3を上げてX1の右下へ移すため、SE_SDA/SE_SCLのU3への引込み、U3.18・C21・C8の3V3、U3への裏面の3V3を外す。
			if(E.PO){const DP=[["SE_SDA","F",[12.38,29.13],[12.38,35.1]],["SE_SDA","F",[12.38,35.1],[12.005,35.475]],["SE_SDA","F",[12.005,35.475],[11.6,35.475]],
					["SE_SCL","B",[11.875,32.6],[11.875,34.35]],["SE_SCL","F",[11.875,34.35],[11.875,35]],["SE_SCL","F",[11.875,35],[11.8,35.075]],["SE_SCL","F",[11.8,35.075],[11.6,35.075]],
					["3V3","F",[6.7,34.4],[6.7,35.91]],["3V3","F",[6.7,35.91],[6.85,36.06]],["3V3","F",[6.85,36.06],[7.1,36.06]],["3V3","F",[8.1,35.875],[7.4,35.875]],
					["3V3","F",[3.9,36.5],[3.9,36.95]],["3V3","F",[3.9,36.95],[4.25,37.3]],["3V3","F",[4.25,37.3],[6.3,37.3]],["3V3","F",[6.3,37.3],[6.7,36.9]],["3V3","F",[6.7,36.9],[6.7,35.91]],
					["3V3","B",[11.3,30.825],[10.9,31.225]],["3V3","B",[10.9,31.225],[10.9,31.85]]];
				const T7=T.filter(t=>!DP.some(d=>t.net===d[0]&&t.layer[0]===d[1]&&((eq(t.a,d[2])&&eq(t.b,d[3]))||(eq(t.b,d[2])&&eq(t.a,d[3])))));if(T.length-T7.length!==DP.length)throw Error("PO: 外す線の数が違う "+(T.length-T7.length));T.length=0;T.push(...T7);
				const V7=V.filter(v=>!(v.net==="SE_SCL"&&eq(v.c,[11.875,34.35])));if(V.length-V7.length!==1)throw Error("PO: viaが見つからない");V.length=0;V.push(...V7);}
			// P2: R13を180°回すのでR13.1への3V3とR13.2へのSE_SCL、R12を上げるのでR12.2から出るSE_SDAの端、C20.1の3V3の左の引出しを外す。
			if(E.P2){const D2=[["3V3","F",[11.3,30.825],[11,31.125]],["3V3","F",[11,31.125],[11,31.4]],["SE_SCL","F",[11.2,32.6],[11.875,32.6]],["SE_SDA","F",[11.75,28.36],[11.75,28.6]],["SE_SDA","F",[12,28.75],[12.38,29.13]],
					["3V3","F",[7.1,34.25],[6.85,34.25]],["3V3","F",[6.85,34.25],[6.7,34.4]]];
				const T8=T.filter(t=>!D2.some(d=>t.net===d[0]&&t.layer[0]===d[1]&&((eq(t.a,d[2])&&eq(t.b,d[3]))||(eq(t.b,d[2])&&eq(t.a,d[3])))));if(T.length-T8.length!==D2.length)throw Error("P2: 外す線の数が違う "+(T.length-T8.length));T.length=0;T.push(...T8);
				const V8=V.filter(v=>!(v.net==="SE_SCL"&&eq(v.c,[11.875,32.6])));if(V.length-V8.length!==1)throw Error("P2: viaが見つからない");V.length=0;V.push(...V8);}
			// P3: R12.1の3V3のvia(11.3,30.825)をC19とR13の間の上(10.55,30.73)へ移すため、via・そこへ入る表面の斜め線・裏面の斜め線を外す。SE_SCLの裏面の縦線はR13.2の高さで止めるので外して引き直す。
			if(E.P3){const D3=[["3V3","F",[11.875,30.25],[11.3,30.825]],["3V3","B",[11.3,30.825],[9.6,29.125]],["SE_SCL","B",[11.875,27.51],[11.875,32.6]]];
				const T9=T.filter(t=>!D3.some(d=>t.net===d[0]&&t.layer[0]===d[1]&&((eq(t.a,d[2])&&eq(t.b,d[3]))||(eq(t.b,d[2])&&eq(t.a,d[3])))));if(T.length-T9.length!==D3.length)throw Error("P3: 外す線の数が違う "+(T.length-T9.length));T.length=0;T.push(...T9);
				const V9=V.filter(v=>!(v.net==="3V3"&&eq(v.c,[11.3,30.825])));if(V.length-V9.length!==1)throw Error("P3: viaが見つからない");V.length=0;V.push(...V9);}}
		require("./full-route-0116.cjs").post(VAR,{tr,via,put,D:UPD});}
	// P10: L1のpin1（ドット側）を1V1、pin2をLXにする（0115の決定。ベースラインのモデルは逆だった）。180°回すのでランドの位置と配線は変わらない。
	if(E.P10&&VAR===4){const c=by.L1,p1=c.pads.find(p=>p.n==="1"),p2=c.pads.find(p=>p.n==="2");if(p1.net!=="VREG_LX"||p2.net!=="1V1"||c.a!==0)throw Error("P10: L1の前提が違う");p1.net="1V1";p2.net="VREG_LX";c.a=180;}
	if(E.P11&&VAR===4)by.C18.value="4.7u / DVDD23";	// P11: BOMに合わせる（ベースラインのモデルは100nだった）。
	// P13: L1を縦（pin1=1V1が上）にしてU2の右へ寄せ、C5・C6を縦にして右端の列（x=11.875、C13/C24と同じ列）へ並べる。C17は横にしてC2の真下へ詰める。
	// VBUS_SENSE（裏面x=12.3）がL1の下から外れる。L1→C5の1V1は表面の横線1本、裏面の幹線は新しいvia(11.3,14.9)から出す。
	if(E.P13&&VAR===4){const eq=(p,q)=>Math.abs(p[0]-q[0])<1e-6&&Math.abs(p[1]-q[1])<1e-6;
		const D=[["1V1","F",[10.4,14.85],[11.9,14.85]],["1V1","F",[11.9,14.85],[11.9,15.75]],["1V1","B",[11.9,14.85],[11.9,16.5]],["1V1","B",[11.9,16.5],[10.2,18.2]],
			["VREG_LX","F",[9.7,18.7],[9.7,17.5]],["VREG_LX","F",[9.7,17.5],[10,17.2]],["VREG_LX","F",[10,17.2],[10,17.1]],["3V3","F",[8.6,14.1],[9.4,14.1]]];if(!E.P14)D.push(["VREG_AVDD","F",[10.8,18.6],[10.8,17.8]]);
		const T2=T.filter(t=>!D.some(d=>t.net===d[0]&&t.layer[0]===d[1]&&((eq(t.a,d[2])&&eq(t.b,d[3]))||(eq(t.b,d[2])&&eq(t.a,d[3])))));if(T.length-T2.length!==D.length)throw Error("P13: 外す線の数が違う "+(T.length-T2.length));T.length=0;T.push(...T2);
		const V2=V.filter(v=>!(v.net==="1V1"&&eq(v.c,[11.9,14.85])));if(V.length-V2.length!==1)throw Error("P13: viaが見つからない");V.length=0;V.push(...V2);
		put("L1",10.3,15.74,270);put("C5",11.875,15.4,270);put("C17",10.05,13.86,0);
		// P14: C6は横のままR5の上に並べる（R5.2→C6.1は元の縦線）。1V1の幹線のviaをC5.1の先（上）へ移し、L1→C5→viaの順に流す。LXはC6.1を避けて早めに斜めに下りる。
		if(E.P14){tr("1V1","F.Cu",[[10.3,14.9],[11.875,14.9],[11.875,14.15]]);via("1V1",11.875,14.15);tr("1V1","B.Cu",[[11.875,14.15],[11.875,16.525],[10.2,18.2]]);
			tr("VREG_LX","F.Cu",[[9.7,18.7],[9.7,17.8],[10.3,17.2],[10.3,16.56]]);}
		else{put("C6",11.875,17.3,90);
			tr("1V1","F.Cu",[[10.3,14.9],[11.3,14.9]]);tr("1V1","F.Cu",[[11.3,14.9],[11.875,14.9]]);via("1V1",11.3,14.9);tr("1V1","B.Cu",[[11.3,14.9],[11.3,17.1],[10.2,18.2]]);	// L1.1→C5.1、幹線はC5.1の横のviaから裏面へ。
			tr("VREG_LX","F.Cu",[[9.7,18.7],[9.7,18.2],[10.3,17.6],[10.3,16.56]]);	// U1.48→L1.2。
			tr("VREG_AVDD","F.Cu",[[10.8,18.6],[10.8,18],[11,17.8],[11.875,17.8]]);}	// R5.2→C6.1。
		tr("3V3","F.Cu",[[8.6,14.195],[9.215,14.195],[9.55,13.86]]);}	// U2.8→C17.1。
	// P15: 利用者決定でVBUS_SENSEをGPIO24（U1.36）からUSB VBUS DET機能のあるGPIO25（U1.37）へ移す。J3.13はGP24になる（pin-netlist・回路図も同時に変更）。
	// 裏面の横線とU1の内側のviaを0.4上（y=24.18）へずらす。
	if(E.P15&&VAR===4){const eq=(p,q)=>Math.abs(p[0]-q[0])<1e-6&&Math.abs(p[1]-q[1])<1e-6,u=by.U1,p36=u.pads.find(p=>p.n==="36"),p37=u.pads.find(p=>p.n==="37");
		if(p36.net!=="VBUS_SENSE"||p37.net!=="GP25")throw Error("P15: U1.36/37の前提が違う");p36.net="GP24";p37.net="VBUS_SENSE";
		const D=[["VBUS_SENSE","B",[12.3,10.6],[12.3,24.58]],["VBUS_SENSE","B",[12.3,24.58],[10.02,24.58]],["VBUS_SENSE","F",[10.6,24.58],[10.02,24.58]]];
		const T2=T.filter(t=>!D.some(d=>t.net===d[0]&&t.layer[0]===d[1]&&((eq(t.a,d[2])&&eq(t.b,d[3]))||(eq(t.b,d[2])&&eq(t.a,d[3])))));if(T.length-T2.length!==D.length)throw Error("P15: 外す線の数が違う "+(T.length-T2.length));T.length=0;T.push(...T2);
		const V2=V.filter(v=>!(v.net==="VBUS_SENSE"&&eq(v.c,[10.02,24.58])));if(V.length-V2.length!==1)throw Error("P15: viaが見つからない");V.length=0;V.push(...V2);
		tr("VBUS_SENSE","B.Cu",[[12.3,10.6],[12.3,24.18],[10.02,24.18]]);via("VBUS_SENSE",10.02,24.18);tr("VBUS_SENSE","F.Cu",[[10.6,24.18],[10.02,24.18]]);}
	// P16: 利用者決定でVBUS_SENSEにノイズ除去のC26（100n）をU1.37の直近（C11とR12の間）に追加し、分圧をR9=47k/R10=68kにする（VBUS 4.4Vで2.60V、5.5Vで3.25V、約43µA）。
	// 場所を作るためR12/R13を0.85下げ、U3を0.15下げる。SE_SCLのviaはU1の内側(10.02,25.6)へ移し、SE_SDAはU1のピン先とC26の間(x=11.425)を下りる。
	if(E.P16&&VAR===4){const eq=(p,q)=>Math.abs(p[0]-q[0])<1e-6&&Math.abs(p[1]-q[1])<1e-6;
		const D=[["SE_SDA","F",[10.9,26.18],[11.3,26.18]],["SE_SDA","F",[11.3,26.18],[11.75,26.63]],["SE_SDA","F",[12,26.6],[12.38,26.98]],["SE_SDA","F",[12.38,26.98],[12.38,27.4]],["SE_SDA","F",[12.38,27.4],[12.38,31.876]],
			["SE_SDA","F",[12.38,31.876],[12.18,32.076]],["SE_SDA","F",[12.18,32.076],[11.9,32.076]],["SE_SCL","F",[10.9,25.78],[11.875,25.78]],["SE_SCL","B",[11.875,25.78],[11.875,30]],["SE_SCL","F",[11.875,29.355],[11.875,31.676]],
			["3V3","F",[11.875,27.7],[11.875,28.17]],["3V3","F",[11.875,28.17],[11.875,28.52]],["3V3","F",[11.875,28],[10.95,28]],["3V3","F",[11.38,28],[11.38,30.145]],
			["3V3","F",[9.9,30.425],[9.9,30.671]],["3V3","F",[10.7,30.425],[10.7,30.671]],["3V3","F",[11.1,30.425],[11.1,30.671]],["3V3","F",[8.1,32.3],[8.271,32.471]],["3V3","F",[8.271,32.471],[8.5,32.471]]];
		const T2=T.filter(t=>!D.some(d=>t.net===d[0]&&t.layer[0]===d[1]&&((eq(t.a,d[2])&&eq(t.b,d[3]))||(eq(t.b,d[2])&&eq(t.a,d[3])))));if(T.length-T2.length!==D.length)throw Error("P16: 外す線の数が違う "+(T.length-T2.length));T.length=0;T.push(...T2);
		const V2=V.filter(v=>!(v.net==="SE_SCL"&&(eq(v.c,[11.875,25.78])||eq(v.c,[11.875,30]))));if(V.length-V2.length!==2)throw Error("P16: viaが見つからない");V.length=0;V.push(...V2);
		const c=JSON.parse(JSON.stringify(by.C3));c.ref="C26";c.value="100n";c.pads[0].net="VBUS_SENSE";c.pads[1].net="GND";M.components.push(c);by.C26=c;put("C26",11.875,26.11,270);	// pin1(VBUS_SENSE)を上にする。
		by.R9.value="47k";by.R10.value="68k";put("R12",11.875,27.91,90);put("R13",11.875,29.71,270);by.U3.y=+(by.U3.y+.15).toFixed(4);
		tr("VBUS_SENSE","F.Cu",[[11,24.18],[11.425,24.18],[11.425,25.61],[11.875,25.61]]);	// U1.37→C26.1（U1のピン先とC11の間を下りる）。
		tr("SE_SCL","F.Cu",[[10.6,25.78],[10.2,25.78],[10.02,25.6]]);via("SE_SCL",10.02,25.6);tr("SE_SCL","B.Cu",[[10.02,25.6],[11.3,25.6],[11.6,25.9],[11.6,30.485],[11.875,30.76]]);via("SE_SCL",11.875,30.76);
		tr("SE_SCL","F.Cu",[[11.875,30.21],[11.875,30.76],[11.875,31.826]]);	// R13.2→via→U3.10。
		tr("SE_SDA","F.Cu",[[10.9,26.18],[11.425,26.18],[11.425,27.11],[11.725,27.41]]);tr("SE_SDA","F.Cu",[[11.875,27.41],[12.38,27.41],[12.38,32.026],[12.18,32.226],[11.9,32.226]]);	// U1.32→R12.2→U3.9。
		tr("3V3","F.Cu",[[11.875,28.41],[11.875,28.81],[11.875,29.21]]);tr("3V3","F.Cu",[[11.875,28.81],[11.38,28.81]]);tr("3V3","F.Cu",[[10.95,28],[11.38,28],[11.38,28.81],[11.38,30.145]]);	// R12.1/R13.1→U3上辺の横線、via(10.95,28)。
		for(const x of [9.9,10.7,11.1])tr("3V3","F.Cu",[[x,30.425],[x,30.821]]);tr("3V3","F.Cu",[[8.1,32.3],[8.421,32.621],[8.5,32.621]]);}	// U3を下げた分、3V3の引込みを伸ばす。
	// P17: VREG_FB（U1.50）をCOUT（C5.1）直近のvia(11.875,14.15)から専用線で取る（Datasheet §6.3.8.1「VREG_FBはCOUTの出力から、LXの真下を避けて」）。
	// 幹線の途中(10.2,21.18)からの分岐を外し、裏面でL1の上を西へ進みx=8.85を下りる（LXの線x=9.4/9.7から0.55以上離す）。
	if(E.P17&&VAR===4){const eq=(p,q)=>Math.abs(p[0]-q[0])<1e-6&&Math.abs(p[1]-q[1])<1e-6;
		const n=T.length,T2=T.filter(t=>!(t.net==="1V1"&&t.layer[0]==="B"&&((eq(t.a,[8.6,21.18])&&eq(t.b,[10.2,21.18]))||(eq(t.b,[8.6,21.18])&&eq(t.a,[10.2,21.18])))));if(n-T2.length!==1)throw Error("P17: FBの分岐が見つからない");T.length=0;T.push(...T2);
		const k=T.length;tr("1V1","B.Cu",[[11.875,14.15],[8.85,14.15],[8.85,20.93],[8.6,21.18]]);for(const t of T.slice(k))t.keepWidth=true;	// FBは電流を流さないので0.09のまま。
		for(const t of T)if(t.net==="1V1"&&t.layer==="F.Cu"&&((t.a[0]===8.6&&t.b[0]===8.6)&&Math.max(t.a[1],t.b[1])>21&&Math.min(t.a[1],t.b[1])<20.7))t.keepWidth=true;}	// U1.50→viaの引出しも同じ。
	// P18: USBのD−（USB_DM）がD+（USB_DP）より約6.8 mm短いので、D−の裏面の縦線（x=8.2）に蛇行を入れて等長にする。
	// 蛇行はx=8.2〜8.2+A（右のFB線x=8.85と0.1以上離す）、横線の間隔0.2、角は0.1の45°面取り。振幅は伸びが6.81 mmになるよう二分法で決める（12周期、高さ4.8）。
	if(E.P18&&VAR===4){const eq=(p,q)=>Math.abs(p[0]-q[0])<1e-6&&Math.abs(p[1]-q[1])<1e-6;
		const n=T.length,T2=T.filter(t=>!(t.net==="USB_DM"&&t.layer[0]==="B"&&((eq(t.a,[8.2,12.4])&&eq(t.b,[8.2,21.52]))||(eq(t.b,[8.2,12.4])&&eq(t.a,[8.2,21.52])))));if(n-T2.length!==1)throw Error("P18: D−の縦線が見つからない");T.length=0;T.push(...T2);
		const X=8.2,c=.1,N=+(process.env.P18N||12),ADD=+(process.env.P18ADD||6.81),y0=14.5,r=v=>+v.toFixed(4);
		const mk=a=>{const P=[[X,12.4],[X,y0]];for(let k=0;k<N;k++){const y=y0+.4*k;P.push([r(X+a-c),r(y)],[r(X+a),r(y+c)],[r(X+a-c),r(y+2*c)],[r(X+c),r(y+2*c)],[X,r(y+3*c)]);if(k<N-1)P.push([r(X+c),r(y+4*c)]);}P.push([X,21.52]);return P;};
		const len=P=>P.slice(1).reduce((s,q,i)=>s+Math.hypot(q[0]-P[i][0],q[1]-P[i][1]),0);
		let lo=c*2,hi=.46;for(let i=0;i<40;i++){const m=(lo+hi)/2;if(len(mk(m))-(21.52-12.4)<ADD)lo=m;else hi=m;}	// 伸びがADDになる振幅aを二分法で求める（a≤0.46）。
		const P=mk(+lo.toFixed(3));
		tr("USB_DM","B.Cu",P);}
	// P21: U3の3V3をU3の左上で直結する（U3.14の横線を左へ延ばしU3.18へ下ろす）。X1・C22を0.15左へ寄せ、X1.3とU3.16の間に3V3の縦線(x=8.25)を通す。
	// XTAL_OUTはC23.1からX1.4とX1.3の間を斜めに抜けて上からX1.3へ入れ直す。C8/C21/C20の横線(y=32.3)はこの縦線につなぎ、C15から左端を下りてくる3V3幹線（約14.6 mm）を撤去する。
	if(E.P21&&VAR===4){const eq=(p,q)=>Math.abs(p[0]-q[0])<1e-6&&Math.abs(p[1]-q[1])<1e-6,D=[
			["3V3",[2.45,21.455],[2.45,26.47]],["3V3",[2.45,26.47],[2.45,31.95]],["3V3",[2.45,31.95],[2.8,32.3]],["3V3",[2.8,32.3],[8.1,32.3]],["3V3",[8.1,32.3],[8.421,32.621]],["3V3",[8.421,32.621],[8.5,32.621]],
			["XTAL_OUT",[8.35,28.41],[8.35,31.1]],["XTAL_OUT",[8.05,31.1],[8.35,31.1]],["XIN",[5.04,29.24],[6.02,29.24]]];
		const n=T.length,T2=T.filter(t=>!(t.layer==="F.Cu"&&D.some(([nn,p,q])=>t.net===nn&&((eq(t.a,p)&&eq(t.b,q))||(eq(t.a,q)&&eq(t.b,p))))));if(n-T2.length!==D.length)throw Error("P21: 撤去対象の数が違う "+(n-T2.length));T.length=0;T.push(...T2);
		put("X1",by.X1.x-.15,by.X1.y,by.X1.a);put("C22",by.C22.x-.15,by.C22.y,by.C22.a);
		tr("XIN","F.Cu",[[4.89,29.24],[5.87,29.24]]);
		tr("XTAL_OUT","F.Cu",[[8.35,28.41],[8.35,29.98]]);tr("XTAL_OUT","F.Cu",[[8.35,29.98],[8,30.33],[8,30.95]]);
		const gv=V.find(v=>v.net==="GND"&&eq(v.c,[7.72,30.34]));if(!gv)throw Error("P21: X1中央のGND viaが無い");gv.c=[7.57,30.34];	// X1中央のGND viaもX1と一緒に動かす。
		tr("3V3","F.Cu",[[2.45,21.455],[2.45,24.98]]);	// C16.1とC15.1を結ぶ部分だけ残す。
		tr("3V3","F.Cu",[[9.9,30.425],[8.25,30.425],[8.25,32.3]]);tr("3V3","F.Cu",[[8.25,32.3],[8.25,32.621],[8.5,32.621]]);tr("3V3","F.Cu",[[6,32.3],[8.25,32.3]]);}
	// P19: 切断領域（切断線38.21より下）の部品を配置する（配線は後段）。J2/J3は保留のため置かない。
	// 部品はベースラインモデルから取り込み、コートヤードの余白を0.1にそろえる。座標はCUTP（ref→[x,y,角]）。旧操作部案（SW1・D2・SW2を横一列、R16をD2の下）を基に、TPは配線元の左右順（左からQSPI_SS・SWCLK・SWDIO・RUN）に並べ替えた。
	const JBIND=new Set();const CUTKEEP=new Set();	// P25: 切断領域で手配線した端子（ref.端子）。経路モデルでNCにしない。
	const CUT=["SW1","D2","SW2","R16","C25","TP1","TP2","TP3","TP4","TP5","TP7","TP8","JP1","R8","TP6","J4"];
	if(E.P19&&VAR===4){const CUTP={SW1:[4.25,41.9,90],D2:[7.4,41.9,90],SW2:[10.55,41.9,90],R16:[7.4,44,0],C25:[7.4,45.1,0],TP8:[3.75,46.5,0],TP1:[6.25,46.5,0],TP2:[8.75,46.5,0],TP7:[11.25,46.5,0],TP5:[3.75,48.5,0],TP4:[6.75,48.5,0],TP3:[9.75,48.5,0],JP1:[3,51,90],R8:[11.75,50.75,0],TP6:[12,54,0],J4:[7.4,55.7,0]};
		for(const r of CUT){const c=JSON.parse(JSON.stringify(BASE.components.find(c=>c.ref===r)));let x=0,y=0;for(const q of c.pads){x=Math.max(x,Math.abs(q.x)+q.w/2);y=Math.max(y,Math.abs(q.y)+q.h/2)}if(c.body){x=Math.max(x,c.body[2],-c.body[0]);y=Math.max(y,c.body[3],-c.body[1])}
			const rr=v=>Math.round(v*1000)/1000;c.area=[-rr(x+.1),-rr(y+.1),rr(x+.1),rr(y+.1)];M.components.push(c);by[r]=c;put(r,...CUTP[r]);}}
	// P20: 切断線をJ2/J3の11番と12番端子の中間（38.21−2.54＝35.67）へ上げ、切断側の部品も2.54上へ平行移動する。切断後はGP10・GP23が切断側になる。
	if(E.P20&&VAR===4){M.cut=35.67;for(const r of CUT)by[r].y=+(by[r].y-2.54).toFixed(4);by.JP1.y=49.5;by.R8.y=49.5;}	// JP1・R8は帯の外に出るので、J2/J3の端子の範囲（y<47.9）より下に置く。
	// P22: 状態LED D2とR16・C25を本体側のX1・C8の左の空き（P21で空いた領域）へ移す。切断後も状態LEDが残る。
	// 5V_SYSは基板上端にしかなく、裏面はUSB_DP(y=12.6)・FB(y=14.15)の横線で塞がれて左下まで引けないため、D2とC25は3V3給電に変える
	// （WS2812B-2020-V6データシートp.1「3.3 V電源対応」、最大定格VDD +3.3〜+5.3 V、VIH 0.55 VDD）。3V3はC8.1の横線(y=32.3)から取る。
	if(E.P22&&VAR===4){for(const r of ["D2","R16","C25"])CUT.splice(CUT.indexOf(r),1);
		by.D2.pads.find(q=>q.n==="4").net="3V3";by.C25.pads.find(q=>q.n==="1").net="3V3";
		put("D2",3.815,32.4,180);put("C25",3.4,30.75,180);put("R16",4.4,34.3,0);	// D2: 4(VDD)=(4.73,31.85)、3(DI)=(4.73,32.95)、2(GND)=(2.9,32.95)、1(DO)=(2.9,31.85)。C25.1=(3.9,30.75)。R16: 1(LED_CTL)=(3.9,34.3)、2=(4.9,34.3)。
		tr("3V3","F.Cu",[[6,32.3],[5.2,32.3],[4.95,32.05]]);tr("3V3","F.Cu",[[3.9,30.75],[4.6,31.45],[4.6,31.6]]);	// C8.1→D2.4、C25.1→D2.4。
		tr("LED_DIN","F.Cu",[[4.9,34.3],[4.9,33.2]]);	// R16.2→D2.3。
		// LED_CTL: U1.28からU1の内側のvia(9,26.2)で裏面へ入り、U1の下(y=26.9)を左へ、x=5.6を下りてD2の左を通り、via(3,34.3)で表へ出てR16.1へ。
		tr("LED_CTL","F.Cu",[[9.4,26.85],[9.4,26.6],[9,26.2]]);via("LED_CTL",9,26.2);
		tr("LED_CTL","B.Cu",[[9,26.2],[8.3,26.9],[5.9,26.9],[5.6,27.2],[5.6,28.4],[3,31],[3,34.3]]);via("LED_CTL",3,34.3);tr("LED_CTL","F.Cu",[[3,34.3],[3.9,34.3]]);}
	// V5=A|B|D（検討用、既定は無効）: LEDの電源を専用の線で引く案。いずれもP22のC8.1→D2.4の3V3枝は外す。
	// A・BはD2・C25を5V_SYS給電に戻し、U4/D1付近の5V_SYSから引く。A: 左端（表裏、既存配線の変更なし）。B: 右端（裏面x=12.435、J3.1の貫通穴を表裏の乗換えに使い、VBUS_SENSEの裏面の縦線を12.3→12.245へ寄せる）。
	// D: 3V3のままLDO出力のC2.1から専用線で引く（他の3V3の銅箔に触れない経路）。内層を使うC案は利用者指示で廃止。
	// P24: TRRS（J4・JP1・R8・TP6）とQSPI_SSのTP8を廃止し、TPはSWCLK・SWDIO・RUN・GND・3V3・5V_SYSの6個を角パッドにして2.54 mm格子の2行×3列に整列する。
	// 上段（本体側）は左からSWCLK・SWDIO・RUN、下段は5V_SYS・3V3・GND。列はグリッド線x=4.86/7.4/9.94。
	if(E.P24&&VAR===4){const TPY=43.18,DEL=["J4","JP1","R8","TP6","TP8"];for(const r of DEL){CUT.splice(CUT.indexOf(r),1);M.components.splice(M.components.indexOf(by[r]),1);delete by[r];}
		const TPP={TP1:[4.86,TPY],TP2:[7.4,TPY],TP7:[9.94,TPY],TP5:[4.86,TPY+2.54],TP4:[7.4,TPY+2.54],TP3:[9.94,TPY+2.54]};
		for(const r in TPP){by[r].pads[0].shape="rect";put(r,...TPP[r],0);}}
	// P25: 切断線をまたぐ配線（GNDと5V_SYSを除く）。U1下の混雑を解くため、LED_CTLの裏面の経路を引き直し、R15を切断領域（SW1とSW2の間）へ移す。
	// SWCLK・SWDIOはU1のピン列と放熱パッドの間の帯にviaを置いて裏面で下ろす。RUNはR15跡のvia(9.1,28.6)から裏面で下ろす。
	// LED_CTLは裏面x=8.7を下りてvia(8.7,34.95)で表へ出し、y=34.95を左へR16.1へ（SWCLK・SWDIO・3V3の裏面の線を表で跨ぐ）。
	// 切断領域はTP上段の上にviaを置いて表でTPへ入る。3V3は既存via(10.95,28)から裏面x=10.95で下ろす。USB_BOOTは左端の裏面x=2.6を下ろす。
	if(E.P25&&VAR===4){const eq=(p,q)=>Math.abs(p[0]-q[0])<1e-6&&Math.abs(p[1]-q[1])<1e-6;
		const OLD=[[[9,26.2],[8.3,26.9]],[[8.3,26.9],[5.9,26.9]],[[5.9,26.9],[5.6,27.2]],[[5.6,27.2],[5.6,28.4]],[[5.6,28.4],[3,31]],[[3,31],[3,34.3]],[[3,34.3],[3.9,34.3]]];
		const n=T.length,T2=T.filter(t=>!(t.net==="LED_CTL"&&OLD.some(([p,q])=>eq(t.a,p)&&eq(t.b,q))));if(n-T2.length!==OLD.length)throw Error("P25: LED_CTLの旧経路が見つからない "+(n-T2.length));T.length=0;T.push(...T2);
		const vi=V.findIndex(v=>v.net==="LED_CTL"&&eq(v.c,[3,34.3]));if(vi<0)throw Error("P25: LED_CTLのvia(3,34.3)が無い");V.splice(vi,1);
		tr("LED_CTL","B.Cu",[[9,26.2],[8.7,26.5],[8.7,34.95]]);via("LED_CTL",8.7,34.95);tr("LED_CTL","F.Cu",[[8.7,34.95],[3.9,34.95],[3.9,34.3]]);
		CUT.push("R15");put("R15",8.1,39,270);	// R15.1(RUN)=(8.1,38.5)、R15.2(RESET_SW)=(8.1,39.5)。
		tr("SWCLK","F.Cu",[[7.8,26.9],[7.8,25.83]]);via("SWCLK",7.8,25.83);
		tr("SWCLK","B.Cu",[[7.8,25.83],[7.8,29.5],[7.95,29.65],[7.95,35.8],[5.6,38.15],[5.6,41.85]]);via("SWCLK",5.6,41.85);tr("SWCLK","F.Cu",[[5.6,41.85],[5.6,42.6]]);
		tr("SWDIO","F.Cu",[[8.2,26.9],[8.2,26.03],[8.4,25.83]]);via("SWDIO",8.4,25.83);
		tr("SWDIO","B.Cu",[[8.4,25.83],[8.4,33.9],[8.15,34.15],[8.15,36],[7.4,36.75],[7.4,41.9]]);via("SWDIO",7.4,41.9);tr("SWDIO","F.Cu",[[7.4,41.9],[7.4,42.6]]);
		tr("RUN","F.Cu",[[8.9,28.11],[9.1,28.31],[9.1,28.6]]);via("RUN",9.1,28.6);
		tr("RUN","B.Cu",[[9.1,28.6],[9.1,41.7],[9.25,41.85]]);via("RUN",9.25,41.85);tr("RUN","F.Cu",[[9.25,41.85],[9.25,42.6]]);
		tr("RUN","B.Cu",[[9.1,36.9],[8.1,37.9]]);via("RUN",8.1,37.9);tr("RUN","F.Cu",[[8.1,37.9],[8.1,38.5]]);
		tr("RESET_SW","F.Cu",[[8.1,39.5],[8.1,40],[9.4,41.3],[9.9,41.3]]);
		tr("USB_BOOT","F.Cu",[[2.9,27.8],[2.9,28.3],[2.6,28.6]]);via("USB_BOOT",2.6,28.6);
		tr("USB_BOOT","B.Cu",[[2.6,28.6],[2.6,40.2],[3,40.6]]);via("USB_BOOT",3,40.6);tr("USB_BOOT","F.Cu",[[3,40.6],[3.6,41.2]]);
		tr("3V3","B.Cu",[[10.95,28],[10.95,44.45],[8.67,44.45]]);via("3V3",8.67,44.45);tr("3V3","F.Cu",[[8.67,44.45],[8,45.12]]);	// 3V3はU1右下の既存via(10.95,28)から裏面で下ろし、TP2・TP7・TP4・TP3の間のviaからTP4へ。
		for(const k of ["SW1.1","SW2.1","TP1.1","TP2.1","TP7.1","TP4.1","R15.1","R15.2"])CUTKEEP.add(k);}
	// P26: TP5（5V_SYS）。利用者案はC5の1V1を左へ移して右側を空けることだったが、C24付近に1V1のviaを置けない（C11.1に重なる）ため、1V1は動かさず0116-193（B案）と同じ並びにする。
	// 裏面の右端を外から5V_SYS（x=12.435）・VBUS_SENSE（x=12.245、C5のvia(11.875,14.15)の右）にする。5V_SYSはJ3.1の代わりにD1のパッド間の右寄りのvia(12.25,10.75)で裏面へ出る。
	// VBUS_SENSEは上端の横線からx=11.87へ下り、via(12.25,10.75)の下でx=12.245へ寄せる。5V_SYSは切断側でy=46.95を左へ、TP5の下のvia(4.86,46.95)から表でTP5。
	if(E.P26&&VAR===4){const eq=(p,q)=>Math.abs(p[0]-q[0])<1e-6&&Math.abs(p[1]-q[1])<1e-6;
		const OLD=[[[11,9.3],[12.3,10.6]],[[12.3,10.6],[12.3,24.18]],[[12.3,24.18],[10.02,24.18]]];
		const n=T.length,T2=T.filter(t=>!(t.layer==="B.Cu"&&t.net==="VBUS_SENSE"&&OLD.some(([p,q])=>eq(t.a,p)&&eq(t.b,q))));if(n-T2.length!==OLD.length)throw Error("P26: 旧経路の数が違う "+(n-T2.length));T.length=0;T.push(...T2);
		tr("VBUS_SENSE","B.Cu",[[11,9.3],[11.87,10.17],[11.87,11.2],[12.245,11.575],[12.245,24.18],[10.02,24.18]]);
		tr("5V_SYS","F.Cu",[[11.9,11.3],[12.25,10.95],[12.25,10.75]]);via("5V_SYS",12.25,10.75);
		tr("5V_SYS","B.Cu",[[12.25,10.75],[12.435,10.935],[12.435,46.585],[12.07,46.95],[4.86,46.95]]);via("5V_SYS",4.86,46.95);tr("5V_SYS","F.Cu",[[4.86,46.95],[4.86,46.3]]);
		CUTKEEP.add("TP5.1");}
	// P27: ピンヘッダJ2（左x=1.25）・J3（右x=13.55）を基準モデルの位置（1番y=9、2.54 mmピッチ、穴1.0/ランド1.6）に置く。J3.13はP15でGP24。
	// 配線が済んだピンだけをHDRKEEPに入れ、他は経路モデルでNCにする（自動配線させない）。
	const HDRKEEP=new Set();
	// P28（2026-12-13 利用者指示「並び替えて対応できるなら並び替えていい、できるだけ数字順」）: J3をU1外周の順（反時計回り）に合わせ、上から降順GP29…GP14にする。J2は昇順のまま。
	// 切断線（11番と12番の間）は維持し、J3の切断側はGP23/GP24からGP15/GP14に変わる。In2でGPIOを交差なしに引くための並び。
	const J3ORD=["5V_SYS","GP29","GP28","GP27","GP26","GP24","GP23","GP22","GP19","GP18","GP16","GP15","GP14","GND","GND","3V3"];
	if(E.P27&&VAR===4){for(const r of ["J2","J3"]){const c=JSON.parse(JSON.stringify(BASE.components.find(c=>c.ref===r)));M.components.push(c);by[r]=c;JBIND.add(r);}
		by.J3.pads.find(q=>q.n==="13").net="GP24";
		if(E.P28)for(const q of by.J3.pads)q.net=J3ORD[+q.n-1];
		if(E.P26){tr("5V_SYS","F.Cu",[[12.25,10.75],[12.25,10],[12.9,9.35]]);HDRKEEP.add("J3.1");}}	// 5V_SYS: P26のvia(12.25,10.75)から表で右上のJ3.1へ。
	// P29（作業中・既定は無効、P29=1で有効）: GPIOのFan-in（2026-12-13 利用者指示「fan-inでGPIO via出して」「電源は基本Dで引いて」）。QFNリング内（x4.3〜10.5、y22〜27）の3V3/1V1/LED_CTL/SE_SCLの線とviaを撤去し、
	// GPIO・電源ピン・LED_CTL・SE_SCLを表の短いスタブでリング内の2列千鳥のviaへ落とす（via位置はCP-SATで選んだ結果を手配線として固定）。GP11/GP12/GP13/GP19は角の容量不足で未配置。
	if(E.P29&&VAR===4){const inR=p=>p[0]>=4.3&&p[0]<=10.5&&p[1]>=22&&p[1]<=27,RN=["3V3","1V1","LED_CTL","SE_SCL"];
		const T2=T.filter(t=>!(RN.includes(t.net)&&(inR(t.a)||inR(t.b))));T.length=0;T.push(...T2);const V2=V.filter(v=>!(RN.includes(v.net)&&inR(v.c)));V.length=0;V.push(...V2);
		const FAN=[["GP0",[[4.2,21.38],[4.725,21.38]]],["GP1",[[4.2,21.78],[5.075,21.78],[5.275,21.98]]],["GP2",[[4.2,22.18],[4.725,22.18]]],["GP3",[[4.2,22.58],[5.125,22.58]]],["GP4",[[4.2,23.38],[5.125,23.38]]],["GP5",[[4.2,23.78],[4.725,23.78]]],["GP6",[[4.2,24.18],[5.075,24.18],[5.225,24.03]]],["GP7",[[4.2,24.58],[4.725,24.58]]],["GP8",[[4.2,25.38],[4.75,25.38],[5,25.13],[5.275,25.13]]],["GP9",[[4.2,25.78],[4.875,25.78],[5.025,25.63]]],["GP10",[[4.2,26.18],[4.775,26.18]]],["GP14",[[5.4,26.98],[5.4,26.055]]],["GP15",[[5.8,26.98],[5.8,26.455]]],["GP16",[[9,26.98],[9,26.605],[8.85,26.455]]],["GP18",[[9.8,26.98],[9.8,26.605],[9.95,26.455]]],["GP22",[[10.6,25.38],[10.075,25.38]]],["GP23",[[10.6,24.98],[9.675,24.98]]],["GP24",[[10.6,24.58],[9.525,24.58],[9.425,24.48]]],["GP26",[[10.6,22.98],[9.925,22.98],[9.525,23.38]]],["GP27",[[10.6,22.58],[9.725,22.58],[9.575,22.73]]],["GP28",[[10.6,22.18],[10.075,22.18]]],["GP29",[[10.6,21.78],[9.925,21.78],[9.525,22.18]]],["1V1",[[4.2,22.98],[4.725,22.98]]],["3V3",[[4.2,24.98],[4.875,24.98],[5.275,24.58]]],["3V3",[[6.2,26.98],[6.2,26.605],[6.35,26.455]]],["1V1",[[7.4,26.98],[7.4,26.455]]],["3V3",[[10.6,23.78],[9.625,23.78],[9.475,23.93]]],["1V1",[[10.6,23.38],[10.075,23.38]]],["LED_CTL",[[9.4,26.98],[9.4,26.405]]],["SE_SCL",[[10.6,25.78],[9.675,25.78]]]];
		for(const [n,p] of FAN){tr(n,"F.Cu",p);via(n,...p[p.length-1]);}
		// c層（In2）でFan-inのviaからJ2/J3へ手配線（幅0.09、レーン間隔0.2）。左はJ2へ昇順の階段、右はJ3へU1外周の順。
		const G2=[["GP0",[[4.725,21.38],[4.725,16.2],[3.2,14.675],[3.2,11.54],[1.25,11.54]]],["GP1",[[5.275,21.98],[5.075,21.78],[3,21.78],[3,14.08],[1.25,14.08]]],
			["GP2",[[4.725,22.18],[2.8,22.18],[2.8,16.62],[1.25,16.62]]],["GP3",[[5.125,22.58],[2.6,22.58],[2.6,19.16],[1.25,19.16]]],["GP4",[[5.125,23.38],[2.4,23.38],[2.4,21.7],[1.25,21.7]]],
			["GP5",[[4.725,23.78],[2.55,23.78],[2.4,23.93],[2.4,24.24],[1.25,24.24]]],["GP6",[[5.225,24.03],[5.075,24.18],[2.6,24.18],[2.6,26.78],[1.25,26.78]]],
			["GP7",[[4.725,24.58],[3,24.58],[3,29.32],[1.25,29.32]]],["GP8",[[5.275,25.13],[3.6,25.13],[3.2,25.53],[3.2,29.5],[2.8,29.9],[2.8,31.86],[1.25,31.86]]],
			["GP9",[[5.025,25.63],[4.45,25.63],[4.3,25.78],[4.3,26.4],[5,27.1],[5,34.4],[1.25,34.4]]],["GP10",[[4.775,26.18],[5.2,26.605],[5.2,36.94],[1.25,36.94]]],
			["GP14",[[5.4,26.055],[5.4,39.48],[13.55,39.48]]],["GP15",[[5.8,26.455],[5.8,36.94],[13.55,36.94]]],
			["GP16",[[8.85,26.455],[11.5,29.105],[11.5,33.5],[12.4,34.4],[13.55,34.4]]],["GP18",[[9.95,26.455],[12.3,28.805],[12.3,31.86],[13.55,31.86]]],
			["GP22",[[10.075,25.38],[11,25.38],[12.4,26.78],[13.55,26.78]]],["GP23",[[9.675,24.98],[12.4,24.98],[13.14,24.24],[13.55,24.24]]],
			["GP24",[[9.425,24.48],[9.525,24.58],[12.2,24.58],[12.2,21.7],[13.55,21.7]]],["GP26",[[9.525,23.38],[9.925,23.78],[12,23.78],[12,19.16],[13.55,19.16]]],
			["GP27",[[9.575,22.73],[11.8,22.73],[11.8,16.62],[13.55,16.62]]],["GP28",[[10.075,22.18],[11.6,22.18],[11.6,15.4],[12.4,14.6],[12.4,14.08],[13.55,14.08]]],
			["GP29",[[9.525,22.18],[9.2,21.855],[9.2,11.54],[13.55,11.54]]]];
		for(const [n,p] of G2){tr(n,"In2.Cu",p);const j=p[p.length-1][0]<7?"J2":"J3",q=by[j].pads.find(q=>q.net===n);HDRKEEP.add(j+"."+q.n);}}
	if(E.P23&&!E.V5&&VAR===4)E.V5="D";	// P23（0116-196）: 利用者がD案を採用。既定でLEDの3V3をC2.1からの専用線にする（V5=A|Bの指定時はそちらを優先）。
	if(E.V5&&E.P22&&VAR===4){const eq=(p,q)=>Math.abs(p[0]-q[0])<1e-6&&Math.abs(p[1]-q[1])<1e-6,P5=E.V5;if(!["A","B","D"].includes(P5))throw Error("V5=A|B|D");
		const D=[[[6,32.3],[5.2,32.3]],[[5.2,32.3],[4.95,32.05]]];const n=T.length,T2=T.filter(t=>!(t.net==="3V3"&&D.some(([p,q])=>eq(t.a,p)&&eq(t.b,q))));if(n-T2.length!==2)throw Error("V5: 3V3枝が見つからない");T.length=0;T.push(...T2);
		if(P5!=="D"){by.D2.pads.find(q=>q.n==="4").net="5V_SYS";by.C25.pads.find(q=>q.n==="1").net="5V_SYS";
			for(const t of T)if(t.net==="3V3"&&(eq(t.a,[3.9,30.75])||eq(t.a,[4.6,31.45])))t.net="5V_SYS";}	// C25.1→D2.4は5V_SYSにする。
		if(P5==="D"){	// C2.1からvia(6.85,13)で裏面へ、U2の上(y=13.8)を左へ、左端(x=3.3→2.55)を下りてvia(3.35,30.1)、表でC25.1へ（C25.1→D2.4は既存の線）。
			tr("3V3","F.Cu",[[7.4,13],[6.85,13]]);via("3V3",6.85,13);
			tr("3V3","B.Cu",[[6.85,13],[6.05,13.8],[3.6,13.8],[3.3,14.1],[3.3,19.95],[3.2,20.05],[3.2,20.35],[2.55,21],[2.55,28],[3.35,28.8],[3.35,30.1]]);via("3V3",3.35,30.1);
			tr("3V3","F.Cu",[[3.35,30.1],[3.75,30.5]]);}
		else if(P5==="A"){
			tr("5V_SYS","F.Cu",[[11.45,11.55],[11.45,10.85],[11.85,10.45],[11.85,9.6]]);via("5V_SYS",11.85,9.6);
			tr("5V_SYS","B.Cu",[[11.85,9.6],[10.85,8.6],[10.7,8.45],[10.1,8.45],[10,8.55],[8,8.55],[7.25,9.3],[5.6,9.3],[5.35,9.05],[4.9,9.05],[4.7,9.25],[4.7,10.65],[3.9,11.45]]);via("5V_SYS",3.9,11.45);
			tr("5V_SYS","F.Cu",[[3.9,11.45],[3.3,12.05],[3.3,12.85],[3.15,13]]);via("5V_SYS",3.15,13);
			tr("5V_SYS","B.Cu",[[3.15,13],[3.15,20.35],[2.5,21],[2.5,28],[3.35,28.85],[3.35,30.1]]);via("5V_SYS",3.35,30.1);
			tr("5V_SYS","F.Cu",[[3.35,30.1],[3.75,30.5]]);}	// via→C25.1（C25.1からD2.4へは既存の線）。
		else{	// BはD2の右下のvia(5.6,34.95)から表へ出て、C8とD2の間(x=5.45)を上がりD2.4へ入る。
			tr("5V_SYS","F.Cu",[[5.6,34.95],[5.45,34.8],[5.45,32.4],[5,31.95]]);via("5V_SYS",5.6,34.95);
			{const c=JSON.parse(JSON.stringify(BASE.components.find(c=>c.ref==="J3")));M.components.push(c);by.J3=c;JBIND.add("J3");	// J3は1番(5V_SYS)以外を配線モデルでNCにする。
				for(const t of T)if(t.net==="VBUS_SENSE"&&t.layer==="B.Cu"){for(const k of ["a","b"]){if(eq(t[k],[12.3,10.6]))t[k]=[12.245,10.545];else if(eq(t[k],[12.3,24.18]))t[k]=[12.245,24.18];}}
				tr("5V_SYS","F.Cu",[[11.9,11.3],[12.35,10.85],[12.35,9.9],[12.9,9.35]]);	// D1.1→J3.1（J3を置くときに必要な接続を兼ねる）。
				tr("5V_SYS","B.Cu",[[12.9,9.35],[12.435,9.815],[12.435,34.5],[11.985,34.95],[5.6,34.95]]);}
}}
	// ①のR6廃止: R6の両パッド位置を表面の縦線で直結し	// ①のR6廃止: R6の両パッド位置を表面の縦線で直結し、FLASH_CSの配線をQSPI_SSへ名前替えする。
	if(process.env.NOR6&&VAR===1){for(const x of [...T,...V])if(x.net==="FLASH_CS")x.net="QSPI_SS";tr("QSPI_SS","F.Cu",[[2.92,17.7],[2.92,19.2]]);}
	tr("VBUS_SENSE","F.Cu",[[2.75,9.45],[3.6,9.45]]);con("VBUS_SENSE","R9.2","R10.1");
	if(process.env.NOR6){const C2=C.filter(c=>c[0]!=="FLASH_CS"&&!c.slice(1).some(q=>q.startsWith("R6.")));C.length=0;C.push(...C2);}
	const RM=JSON.parse(JSON.stringify(M,(k,v)=>k==="net"&&v==="GND"?"NC":v));
	if(E.P19&&VAR===4)for(const c of RM.components)if(CUT.includes(c.ref))for(const q of c.pads)if(!CUTKEEP.has(c.ref+"."+q.n))q.net="NC";
	for(const c of RM.components)if(JBIND.has(c.ref))for(const q of c.pads)if(E.P27?!HDRKEEP.has(c.ref+"."+q.n):q.n!=="1")q.net="NC";	// V5=B: J3は1番(5V_SYS)だけを使う。	// P19は配置のみ。切断側の部品は自動配線させない。
	// SKIPのピンは未配線のまま残す（自動配線させない）。カンマ区切りで指定する。
	const SKIP=(process.env.SKIP??"").split(",").filter(Boolean);for(const t of SKIP){const [r,n]=t.split(".");const q=RM.components.find(c=>c.ref===r).pads.find(p=>p.n===n);q.net="NC"}
	// 配置済み部品の2端子以上のネットを対象とする。単独ピンのネット（GPIO・SWD・USB_BOOT・RESET_SW）は結線しない。
	const GEO=require("./conn-check-0116.cjs").check(M,T,V,[["U5.1","U5.6"],["U5.3","U5.4"]]);for(const [n,gs] of Object.entries(GEO.groups))for(const g of gs)for(let i=1;i<g.length;i++)C.push([n,g[0],g[i]]);	// 接続宣言は形状の連結成分から作る。
	if(Object.keys(GEO.bad).length)console.error("geo",JSON.stringify(GEO.bad));
	// P12: 電源の線（VREG_LX・1V1・USB_VBUS・5V_SYS）を、異ネットとの間隔0.1を保てる範囲で最大0.25 mmまで太くする。
	if(E.P12&&VAR===4){const n=require("./widen-power-0116.cjs").widen(T,V,M,{nets:["VREG_LX","1V1","USB_VBUS","5V_SYS"],maxW:.25});console.error("P12: 太くした線",n);}
	const r=routeModel(RM,null,0,null,false,{generic:true,usbInternalLinks:true,noInner:true,noFanOut:true,fixed:{tracks:T,vias:V,connect:C}}),v=r.validation;
	const bad=CHECKS.filter(k=>v[k]?.length),len=n=>r.tracks.filter(t=>t.net===n).reduce((s,t)=>s+Math.hypot(t.a[0]-t.b[0],t.a[1]-t.b[1]),0);
	const {obbOverlap,obbAabb}=require("./gen3-place-0116.cjs");
	const CA=M.components.filter(c=>c.area);const ov=[];for(let i=0;i<CA.length;i++)for(let j=i+1;j<CA.length;j++)if(obbOverlap(CA[i],CA[j]))ov.push(CA[i].ref+"-"+CA[j].ref);
	const band=[...G3,...G4].filter(r=>{const b=obbAabb(by[r]);return b[0]<2.32-1e-6||b[2]>12.48+1e-6});
	// 切断側の検査: 切断線から0.8以上離す、基板端から0.3以上離す、J2/J3の端子のある範囲（y<47.9）は帯x∈[2.32,12.48]に入れる。
	const cutBad=E.P19&&VAR===4?CUT.filter(r=>{const b=obbAabb(by[r]);return b[1]<M.cut+.8-1e-6||b[0]<.3-1e-6||b[2]>14.5+1e-6||b[3]>62.2+1e-6||(b[1]<47.9&&(b[0]<2.32-1e-6||b[2]>12.48+1e-6))}):[];
	const dist=Object.fromEntries(G3.map(r=>[r,+Math.hypot(by[r].x-by.U1.x,by[r].y-by.U1.y).toFixed(2)]));
	const g3b=G3.map(r=>obbAabb(by[r]));const g3box=[Math.min(...g3b.map(b=>b[1])),Math.max(...g3b.map(b=>b[3]))].map(v=>+v.toFixed(2));
	const auto=r.tracks.filter(t=>t.kind!=="hand").length+r.vias.filter(x=>x.kind!=="hand").length;if(auto)console.error("auto",JSON.stringify(r.tracks.filter(t=>t.kind!=="hand").map(t=>[t.net,t.layer,t.a,t.b])),JSON.stringify([...new Set(r.tracks.filter(t=>t.kind!=="hand").map(t=>t.net)),...new Set(r.vias.filter(x=>x.kind!=="hand").map(x=>x.net))]));const g4b=G4.map(r=>obbAabb(by[r])),g4dist=Object.fromEntries(G4.map(r=>[r,+Math.hypot(by[r].x-by.U1.x,by[r].y-by.U1.y).toFixed(2)]));const HP=["J2","J3"].filter(k=>by[k]).flatMap(k=>by[k].pads.map(q=>[by[k].x+q.x,by[k].y+q.y])),inH=p=>HP.some(q=>Math.hypot(p[0]-q[0],p[1]-q[1])<.8);	// P27: ヘッダのランド内に入る端点は帯の外でも許す。
	const wob=[];for(const t of r.tracks)for(const p of [t.a,t.b])if(!inH(p)&&(p[0]-t.width/2<2.32-1e-6||p[0]+t.width/2>12.48+1e-6))wob.push(t.net);for(const x of r.vias)if(x.c[0]-x.size/2<2.32-1e-6||x.c[0]+x.size/2>12.48+1e-6)wob.push("via:"+x.net);	// 配線・viaの帯外。
	const row={...(E.P19&&VAR===4?{cutBad,cutY:[Math.min(...CUT.map(r=>obbAabb(by[r])[1])),Math.max(...CUT.map(r=>obbAabb(by[r])[3]))].map(v=>+v.toFixed(2))}:{}),wireOutOfBand:[...new Set(wob)],unrouted:SKIP,step:out,g4Y:[Math.min(...g4b.map(b=>b[1])),Math.max(...g4b.map(b=>b[3]))].map(v=>+v.toFixed(2)),g4dist,autoRouted:auto,input:inDir,incomplete:Object.keys(v.incomplete),bad,courtyardOverlaps:ov,outOfBand:band,g3Y:g3box,g3MeanDist:+(Object.values(dist).reduce((a,b)=>a+b,0)/G3.length).toFixed(2),dist,vias:r.vias.length,lengthMm:+r.tracks.reduce((s,t)=>s+Math.hypot(t.a[0]-t.b[0],t.a[1]-t.b[1]),0).toFixed(2),usbP:+len("USB_D_P").toFixed(2),usbN:+len("USB_D_N").toFixed(2),bottom:+Math.max(...M.components.filter(c=>c.area).map(c=>obbAabb(c)[3])).toFixed(2)};
	console.log(JSON.stringify(row));for(const k of bad)console.log(k,JSON.stringify(v[k]).slice(0,800));
	writeCandidate({t:{model:M},r,row:{...row,note:"step43: 配置済み部品を全結線（V="+VAR+"）。GNDは結線なし。"}},path.join(__dirname,out));
	if(!process.env.NOIMG)gridImages(path.join(__dirname,out));
}
main();
