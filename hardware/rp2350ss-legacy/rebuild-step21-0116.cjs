// 0116 step21: step20-b配置に対し、U4を+x端へ、R1をJ1.A5直下に縦置き（U5を必要なだけ下げる）、USB_VBUSをU4.4/U4.5間のviaでB.Cuへ落とす固定配線を加えて再配線する。
// 使い方: node rebuild-step21-0116.cjs 入力ディレクトリ 出力ディレクトリ
const fs=require("node:fs"),path=require("node:path");
const {routeModel}=require("./route-rgb-draft.cjs"),{writeCandidate}=require("./u1-port-clear-0116.cjs"),{gridImages}=require("./grid-overlay-0116.cjs"),{courtyard}=require("./port-gap-0116.cjs"),TPL=require("./usb-template-0116.cjs");
const CHECKS=["shorts","clearanceViolations","viaSpacing","viaInPad","keepoutViolations","outside"];
const rot=(x,y,a)=>{const t=-a*Math.PI/180;return [x*Math.cos(t)-y*Math.sin(t),x*Math.sin(t)+y*Math.cos(t)]};
const ov=(a,b)=>Math.min(a[2],b[2])-Math.max(a[0],b[0])>1e-6&&Math.min(a[3],b[3])-Math.max(a[1],b[1])>1e-6;
function overlaps(M){const r=[];for(let i=0;i<M.components.length;i++)for(let j=i+1;j<M.components.length;j++)if(ov(courtyard(M.components[i]),courtyard(M.components[j])))r.push(M.components[i].ref+"-"+M.components[j].ref);return r}
function main(){
	const [inDir,out]=process.argv.slice(2),M=JSON.parse(fs.readFileSync(path.join(__dirname,inDir,"pcb-14.8-rgb-model.json"),"utf8")),by=Object.fromEntries(M.components.map(c=>[c.ref,c]));
	by.U4.x=+(process.env.U4X||10.78);by.R1.x=8.65;by.R1.a=270;by.R1.y=+(process.env.R1Y||8.95);
	const dy=+(process.env.UDY||.25);for(const r of ["U5","D1","C1","R2"])by[r].y+=dy;		// U5と、その下の部品を同量下げる。
	console.log("overlaps",overlaps(M).join(","));
	const FIXED=TPL.build(M),u4=by.U4,vx=u4.x,vy=u4.y-1.05,pad=(c,n)=>{const p=c.pads.find(p=>p.n===n),v=rot(p.x,p.y,c.a);return [c.x+v[0],c.y+v[1]]},A=pad(by.J1,"A4B9");
	FIXED.tracks.push({net:"USB_VBUS",layer:"F.Cu",a:A,b:[A[0],A[1]+.28],width:.09,kind:"vbus-template"},{net:"USB_VBUS",layer:"F.Cu",a:[A[0],A[1]+.28],b:[vx,A[1]+.28+(vx-A[0])],width:.09,kind:"vbus-template"},{net:"USB_VBUS",layer:"F.Cu",a:[vx,A[1]+.28+(vx-A[0])],b:[vx,vy],width:.09,kind:"vbus-template"});
	FIXED.vias.push({net:"USB_VBUS",c:[vx,vy],size:.45,drill:.2,kind:"vbus-template"});
	const RM=JSON.parse(JSON.stringify(M,(k,v)=>k==="net"&&v==="GND"?"NC":v)),r=routeModel(RM,null,0,null,false,{generic:true,usbInternalLinks:true,viaCost:2,noInner:true,fixed:FIXED,blockRects:[[0,0,14.8,6.65]]}),v=r.validation;
	for(const t of r.tracks)t.width=.09;
	const bad=CHECKS.filter(k=>v[k]?.length),len=n=>r.tracks.filter(t=>t.net===n).reduce((s,t)=>s+Math.hypot(t.a[0]-t.b[0],t.a[1]-t.b[1]),0);
	const row={step:out,input:inDir,incomplete:Object.keys(v.incomplete),bad,vias:r.vias.length,lengthMm:+r.tracks.reduce((s,t)=>s+Math.hypot(t.a[0]-t.b[0],t.a[1]-t.b[1]),0).toFixed(2),usbP:+len("USB_D_P").toFixed(2),usbN:+len("USB_D_N").toFixed(2),vbus:+len("USB_VBUS").toFixed(2),bottom:Math.max(...M.components.map(c=>courtyard(c)[3]))};
	console.log(JSON.stringify(row));
	r.validation.nonGroundTotal=v.nonGroundTotal;
	writeCandidate({t:{model:M},r,row:{...row,note:"step21: U4右寄せ・R1縦置き・VBUS via(U4.4/U4.5間)。GNDは結線なし。"}},path.join(__dirname,out));
	gridImages(path.join(__dirname,out));
}
main();
