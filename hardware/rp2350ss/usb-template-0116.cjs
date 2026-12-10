// 0116: USB-C(J1)のD+/D−を、J1パッド列より上を使わず、D+/D−を対称な形で、U5(USBLC6-2SC6、a=0)直近まで引く固定配線を生成する。
// J1のA/B側パッドの束ねは、ペアの交差が1回必要なため、D+のA6側だけB.Cuで1回跨ぐ（ビア2個）。D−はF.Cuのみ。U5側はビアなし。幅0.09 mm。
const rot=(x,y,a)=>{const t=-a*Math.PI/180;return [x*Math.cos(t)-y*Math.sin(t),x*Math.sin(t)+y*Math.cos(t)]};
const W=.09,r2=v=>Math.round(v*1e4)/1e4;
function build(M){
	const j=M.components.find(c=>c.ref==="J1"),u=M.components.find(c=>c.ref==="U5");
	if(u.a!==0)throw Error("U5は0度のみ対応");
	const pad=(c,n)=>{const p=c.pads.find(p=>p.n===n);const v=rot(p.x,p.y,c.a);return [r2(c.x+v[0]),r2(c.y+v[1])]};
	const B6=pad(j,"B6"),A7=pad(j,"A7"),A6=pad(j,"A6"),B7=pad(j,"B7"),P1=pad(u,"1"),P4=pad(u,"4"),y0=B6[1];
	const xc=(A7[0]+A6[0])/2,xl=xc-.25,xr=xc+.25;						// トランク（D+: xl、D−: xr）。
	const yA=y0+1.28,yB=yA+.5,yV1=y0+.98,yV2=yB+.5;						// 8.6/9.1相当、V1 8.3相当、V2 9.6相当。
	const T=[],V=[],t=(net,layer,pts)=>{for(let i=1;i<pts.length;i++)T.push({net,layer,a:pts[i-1],b:pts[i],width:W,kind:"usb-template"})};
	const v=(net,c)=>V.push({net,c,size:.45,drill:.2,kind:"usb-template"});
	// D+: B6は斜めでトランクへ、A6はB.Cuで跨いでV2からトランクへ。
	t("USB_D_P","F.Cu",[B6,[B6[0],yA],[xl,yB],[xl,yV2],[xl,P1[1]],P1]);
	t("USB_D_P","F.Cu",[A6,[A6[0],yV1]]);v("USB_D_P",[A6[0],yV1]);v("USB_D_P",[xl,yV2]);
	t("USB_D_P","B.Cu",[[A6[0],yV1],[A6[0],yB],[xl,yV2]]);
	// D−: A7とB7をF.Cuで(xr,yB)に集め、トランクをU5のpin4へ。
	t("USB_D_N","F.Cu",[A7,[A7[0],yA],[xr,yB],[xr,P4[1]],P4]);
	t("USB_D_N","F.Cu",[B7,[B7[0],yA],[xr,yB]]);
	return {tracks:T,vias:V,connect:[["USB_D_P","J1.B6","J1.A6"],["USB_D_P","J1.A6","U5.1"],["USB_D_N","J1.A7","J1.B7"],["USB_D_N","J1.B7","U5.4"]]};
}
module.exports={build};
