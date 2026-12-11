// 0116 step22: step21配置から、R2をJ1.B5直下に縦置き、R3も縦置きにして候補位置を総当たりで配線し、via・配線長・鋭角で選ぶ。
// 使い方: node rebuild-step22-0116.cjs 入力ディレクトリ 出力ディレクトリ   （環境変数 VBUSVIA=1 でU4.4/U4.5間のVBUS via固定配線を使う）
const fs=require("node:fs"),path=require("node:path");
const {routeModel}=require("./route-rgb-draft.cjs"),{writeCandidate}=require("./u1-port-clear-0116.cjs"),{gridImages}=require("./grid-overlay-0116.cjs"),{courtyard}=require("./port-gap-0116.cjs"),TPL=require("./usb-template-0116.cjs");
const CHECKS=["shorts","clearanceViolations","viaSpacing","viaInPad","keepoutViolations","outside"];
const rot=(x,y,a)=>{const t=-a*Math.PI/180;return [x*Math.cos(t)-y*Math.sin(t),x*Math.sin(t)+y*Math.cos(t)]};
const ov=(a,b,m)=>Math.min(a[2],b[2])-Math.max(a[0],b[0])>m&&Math.min(a[3],b[3])-Math.max(a[1],b[1])>m;
const GAP=+(process.env.GAP||.15),dist=(t)=>Math.hypot(t.a[0]-t.b[0],t.a[1]-t.b[1]);
function legal(M,ref){const c=M.components.find(c=>c.ref===ref),cy=courtyard(c);if(cy[0]<2.32||cy[2]>12.48)return false;for(const o of M.components)if(o!==c&&ov(cy,courtyard(o),o.ref==="J1"?1e-6:-GAP))return false;return true}
function routeOne(M,vbusVia){
	const by=Object.fromEntries(M.components.map(c=>[c.ref,c])),FIXED=TPL.build(M),pad=(c,n)=>{const p=c.pads.find(p=>p.n===n),v=rot(p.x,p.y,c.a);return [c.x+v[0],c.y+v[1]]};
	if(vbusVia){const u4=by.U4,vx=u4.x,vy=u4.y-1.05,A=pad(by.J1,"A4B9"),k=A[1]+.28,w=.09;
		FIXED.tracks.push({net:"USB_VBUS",layer:"F.Cu",a:A,b:[A[0],k],width:w,kind:"vbus-template"},{net:"USB_VBUS",layer:"F.Cu",a:[A[0],k],b:[vx,k+vx-A[0]],width:w,kind:"vbus-template"},{net:"USB_VBUS",layer:"F.Cu",a:[vx,k+vx-A[0]],b:[vx,vy],width:w,kind:"vbus-template"});
		FIXED.vias.push({net:"USB_VBUS",c:[vx,vy],size:.45,drill:.2,kind:"vbus-template"})}
	const RM=JSON.parse(JSON.stringify(M,(k,v)=>k==="net"&&v==="GND"?"NC":v)),r=routeModel(RM,null,0,null,false,{generic:true,usbInternalLinks:true,viaCost:+(process.env.VIAC||8),noInner:true,fixed:FIXED,blockRects:[[0,0,14.8,6.65]]});
	for(const t of r.tracks)t.width=.09;return r}
function underBody(M,r){let L=0;for(const t of r.tracks){if(t.layer!=="F.Cu")continue;for(const c of M.components){if(c.ref==="J1")continue;const cy=courtyard(c);if(c.pads.some(p=>p.net===t.net))continue;const n=8;for(let i=0;i<n;i++){const x=t.a[0]+(t.b[0]-t.a[0])*(i+.5)/n,y=t.a[1]+(t.b[1]-t.a[1])*(i+.5)/n;if(x>cy[0]&&x<cy[2]&&y>cy[1]&&y<cy[3])L+=dist(t)/n}}}return L}
function eval_(r,M){const v=r.validation,bad=CHECKS.filter(k=>v[k]?.length),len=r.tracks.reduce((s,t)=>s+dist(t),0);return {incomplete:Object.keys(v.incomplete),bad,vias:r.vias.length,len:+len.toFixed(2),under:+(M?underBody(M,r):0).toFixed(2),score:(M?60*underBody(M,r):0)+Object.keys(v.incomplete).length*1000+bad.length*1000+r.vias.length*10+len}}
function main(){
	const [inDir,out]=process.argv.slice(2),M0=JSON.parse(fs.readFileSync(path.join(__dirname,inDir,"pcb-14.8-rgb-model.json"),"utf8")),vb=!!process.env.VBUSVIA;
	const get=(M,r)=>M.components.find(c=>c.ref===r);let best=null,n=0;
	const R2Y=+(process.env.R2Y||8.95);
	for(const r3a of [90,270])for(let x=3.5;x<=5.3;x=Math.round((x+.05)*100)/100)for(let y=8.4;y<=12.4;y=Math.round((y+.05)*100)/100){
		const M=JSON.parse(JSON.stringify(M0));const r2=get(M,"R2");r2.x=5.65;r2.y=R2Y;r2.a=270;const r3=get(M,"R3");r3.x=x;r3.y=y;r3.a=r3a;
		if(!legal(M,"R2")||!legal(M,"R3"))continue;
		let r;try{r=routeOne(M,vb)}catch(e){continue}n++;const e=eval_(r,M);
		if(!best||e.score<best.e.score){best={M,r,e,pose:[x,y,r3a]};console.log("best",JSON.stringify({...e,pose:best.pose}))}}
	console.log("tried",n);
	if(process.env.STAGE2&&best){const base=best.M,start=best.pose;let b2=best;
		for(const r3a of [90,270])for(const dx of [-.5,-.25,0,.25])for(const dy of [-.5,-.25,0,.25,.5])for(let x=3.5;x<=5.3;x+=.25)for(let y=8.4;y<=12.4;y+=.25)for(const a of [0,90,180,270]){
			const M=JSON.parse(JSON.stringify(base));const r3=get(M,"R3");r3.x=start[0]+dx;r3.y=start[1]+dy;r3.a=r3a;const r4=get(M,"R4");r4.x=x;r4.y=y;r4.a=a;
			if(!legal(M,"R3")||!legal(M,"R4")||!legal(M,"R2"))continue;
			let r;try{r=routeOne(M,vb)}catch(e){continue}n++;const e=eval_(r,M);
			if(e.score<b2.e.score){b2={M,r,e,pose:[r3.x,r3.y,r3a,x,y,a]};console.log("best2",JSON.stringify({...e,pose:b2.pose}))}}
		best=b2}if(!best)throw Error("no legal");
	const row={step:out,input:inDir,...best.e,r3:best.pose,vbusVia:vb,bottom:Math.max(...best.M.components.map(c=>courtyard(c)[3]))};
	best.r.validation.nonGroundTotal=best.r.validation.nonGroundTotal;
	writeCandidate({t:{model:best.M},r:best.r,row:{...row,note:"step22: R2をJ1.B5直下に縦置き、R3縦置き探索。GNDは結線なし。"}},path.join(__dirname,out));
	gridImages(path.join(__dirname,out));
}
main();
