// 0116: 白紙再作成step4。J1直結部品（U5/D1/R1/R2/C3/R9）を、配線トポロジーと上詰めを考慮して再配置し、配線する。U2は固定。
// 手順: 焼きなましで候補を作り、上位候補を全て配線して、接続完了→上詰め・ビア・配線長の合成点で選ぶ。製造不可。
const fs=require("node:fs"),path=require("node:path");
const {routeModel}=require("./route-rgb-draft.cjs"),{writeCandidate}=require("./u1-port-clear-0116.cjs"),{courtyard}=require("./port-gap-0116.cjs"),{gridImages}=require("./grid-overlay-0116.cjs");
const TPL=process.env.TEMPLATE?require("./usb-template-0116.cjs"):null;let FIXED=null;const PARTS=(process.env.PARTS||"U5,D1,R1,R2,C3,R9").split(","),YMAX=+(process.env.YMAX||99),XC=7.4,XL=XC-5.08,XR=XC+5.08,WEIGHT={USB_D_P:process.env.DATAW?+process.env.DATAW:process.env.NODATA?.3:3,USB_D_N:process.env.DATAW?+process.env.DATAW:process.env.NODATA?.3:3,CC1:1.5,CC2:1.5,USB_VBUS:process.env.NOVBUS?0:1},BW=+(process.env.BW||1.5),SW=+(process.env.SW||4),SEP=+(process.env.SEP||.35);
const CHECKS=["shorts","clearanceViolations","viaSpacing","viaInPad","keepoutViolations","outside"];
const rot=(x,y,a)=>{const t=-a*Math.PI/180;return [x*Math.cos(t)-y*Math.sin(t),x*Math.sin(t)+y*Math.cos(t)]};
const padPos=(c,p)=>{const v=rot(p.x,p.y,c.a);return [c.x+v[0],c.y+v[1]]};
function rng(seed){let s=seed>>>0;return ()=>{s=(s+0x6D2B79F5)>>>0;let t=s;t=Math.imul(t^t>>>15,t|1);t^=t+Math.imul(t^t>>>7,t|61);return ((t^t>>>14)>>>0)/4294967296}}
function mst(pts){if(pts.length<2)return 0;const used=[0],d=pts.map(p=>Math.hypot(p[0]-pts[0][0],p[1]-pts[0][1]));d[0]=Infinity;let s=0;for(let k=1;k<pts.length;k++){let j=-1;for(let i=0;i<pts.length;i++)if(!used.includes(i)&&(j<0||d[i]<d[j]))j=i;s+=d[j];used.push(j);for(let i=0;i<pts.length;i++)if(!used.includes(i))d[i]=Math.min(d[i],Math.hypot(pts[i][0]-pts[j][0],pts[i][1]-pts[j][1]))}return s}
const bottom=(M,by)=>Math.max(...PARTS.map(r=>courtyard(by[r])[3]));
function cost(M,by){
	// 重み付き最小全域木（GND以外）＋上詰め（群の下端と各部品のy）＋0.35 mm未満の詰まり罰則（配線通路の確保）。
	const nets={};for(const c of M.components)for(const p of c.pads)if(p.net!=="GND"&&p.net!=="NC")(nets[p.net]??=[]).push(padPos(c,p));
	let s=0;for(const [n,l] of Object.entries(nets))s+=(WEIGHT[n]??1)*mst(l);
	s+=BW*bottom(M,by);for(const r of PARTS)s+=.15*by[r].y;
	const cy=M.components.map(c=>[c.ref,courtyard(c)]);
	for(let i=0;i<cy.length;i++)for(let j=i+1;j<cy.length;j++){const a=cy[i][1],b=cy[j][1],sep=Math.max(a[0]-b[2],b[0]-a[2],a[1]-b[3],b[1]-a[3]);if(sep<SEP)s+=.8*(SEP-sep)}
	return s;
}
const rotp=(x,y,a)=>{const t=-a*Math.PI/180;return [x*Math.cos(t)-y*Math.sin(t),x*Math.sin(t)+y*Math.cos(t)]};
function padHit(c){if(!FIXED)return false;for(const p of c.pads){const [dx,dy]=rotp(p.x,p.y,c.a),q=((c.a%180)+180)%180===90,w=q?p.h:p.w,h=q?p.w:p.h,b=[c.x+dx-w/2-.12,c.y+dy-h/2-.12,c.x+dx+w/2+.12,c.y+dy+h/2+.12];
	for(const t of FIXED.tracks){const m=t.width/2,bb=[Math.min(t.a[0],t.b[0])-m,Math.min(t.a[1],t.b[1])-m,Math.max(t.a[0],t.b[0])+m,Math.max(t.a[1],t.b[1])+m];if(Math.min(b[2],bb[2])-Math.max(b[0],bb[0])>0&&Math.min(b[3],bb[3])-Math.max(b[1],bb[1])>0)return true}
	for(const v of FIXED.vias){const r=v.size/2+.12;if(v.c[0]+r>b[0]&&v.c[0]-r<b[2]&&v.c[1]+r>b[1]&&v.c[1]-r<b[3])return true}}return false}
function legal(M,by,only){
	if(process.env.ORDER&&by.U5&&by.D1&&(process.env.ORDER==="left"?by.U5.x>=by.D1.x:by.U5.x<=by.D1.x))return false;
	const hit=(u,v)=>Math.min(u[2],v[2])-Math.max(u[0],v[0])>.05&&Math.min(u[3],v[3])-Math.max(u[1],v[1])>.05;
	for(const r of (only?[only]:PARTS)){const b=courtyard(by[r]);if(b[0]<XL||b[2]>XR||b[1]<.25||b[3]>YMAX)return false;if(padHit(by[r]))return false;for(const o of M.components)if(o!==by[r]&&hit(b,courtyard(o)))return false}
	return true;
}
function evaluate(M,SHARE,VW){
	const by=Object.fromEntries(M.components.map(c=>[c.ref,c])),RM=process.env.NOGND?JSON.parse(JSON.stringify(M,(k,v)=>k==='net'&&(v==='GND'||(process.env.NOVBUS&&v==='USB_VBUS')||(process.env.NODATA&&(v==='USB_D_P'||v==='USB_D_N')))?'NC':v)):M,r=routeModel(RM,null,0,null,false,{generic:true,groundShare:SHARE,topOnly:!!process.env.TOPONLY,usbInternalLinks:!!process.env.USBLINK,viaCost:process.env.VIAC?+process.env.VIAC:undefined,noInner:!!process.env.NOINNER,fixed:FIXED,blockRects:process.env.BLOCKY?[[0,0,14.8,+process.env.BLOCKY]]:undefined}),v=r.validation;
	if(process.env.TRACKW)for(const t of r.tracks)t.width=+process.env.TRACKW;
	const len=r.tracks.reduce((s,t)=>s+Math.hypot(t.a[0]-t.b[0],t.a[1]-t.b[1]),0),inc=Object.keys(v.incomplete).length,bot=bottom(M,by);
	
	// 3-7対応の品質指標（REVIEW=1）: ペア同層・対称ビア、U5のJ1直近、J1パッド列より上の禁止、内層(In2)不使用、鋭角・非45°、低速信号のビア抑制。
	const rv=(()=>{if(!process.env.REVIEW)return {pen:0};
		const by=n=>r.tracks.filter(t=>t.net===n),len=n=>by(n).reduce((q,t)=>q+Math.hypot(t.a[0]-t.b[0],t.a[1]-t.b[1]),0),vi=n=>r.vias.filter(v=>v.net===n).length;
		const ls=n=>[...new Set(by(n).map(t=>t.layer))].sort().join(),lp=len("USB_D_P"),ln=len("USB_D_N");
		let pen=0;const info={};
		if(ls("USB_D_P")!==ls("USB_D_N"))pen+=500;pen+=150*Math.abs(vi("USB_D_P")-vi("USB_D_N"))+60*Math.abs(lp-ln);
		const up=r.tracks.reduce((q,t)=>q+(Math.min(t.a[1],t.b[1])<6.7?Math.hypot(t.a[0]-t.b[0],t.a[1]-t.b[1]):0),0);pen+=300*up;info.up=+up.toFixed(2);
		const inner=r.tracks.filter(t=>t.layer==="In2.Cu").length+r.vias.length*0;pen+=1000*inner;
		for(const n of ["CC1","CC2","VBUS_SENSE","5V_SYS"])pen+=60*vi(n);
		pen+=40*(vi("USB_VBUS"));
		// 角度: 同ネット・同層で端点を共有する2線分の交角。
		let acute=0,nonstd=0;const ends={};
		for(const t of r.tracks)for(const [p,q] of [[t.a,t.b],[t.b,t.a]]){const k=[p[0].toFixed(3),p[1].toFixed(3),t.layer,t.net].join();(ends[k]??=[]).push([q[0]-p[0],q[1]-p[1]])}
		for(const v of Object.values(ends))if(v.length===2){const a1=Math.atan2(v[0][1],v[0][0])*180/Math.PI,a2=Math.atan2(v[1][1],v[1][0])*180/Math.PI,g=Math.abs(((a1-a2+180)%360+360)%360-180);if(g<89)acute++;if(Math.abs(g-Math.round(g/45)*45)>1)nonstd++}
		pen+=25*acute+8*nonstd;info.acute=acute;info.nonstd=nonstd;
		// J1パッド→U5の最長分岐（スタブ長）を抑える。
		const G={},key=(p,l)=>p[0].toFixed(2)+","+p[1].toFixed(2)+","+l;
		for(const t of r.tracks)if(t.net==="USB_D_P"||t.net==="USB_D_N"){const a=key(t.a,t.layer),b=key(t.b,t.layer),w=Math.hypot(t.a[0]-t.b[0],t.a[1]-t.b[1]);(G[a]??=[]).push([b,w]);(G[b]??=[]).push([a,w])}
		for(const v of r.vias)if(v.net==="USB_D_P"||v.net==="USB_D_N"){const ks=Object.keys(G).filter(k=>k.startsWith(v.c[0].toFixed(2)+","+v.c[1].toFixed(2)+","));for(const a of ks)for(const b of ks)if(a!==b)G[a].push([b,0])}
		const U5=M.components.find(c=>c.ref==="U5"),J1=M.components.find(c=>c.ref==="J1");let stub=0;
		for(const net of ["USB_D_P","USB_D_N"]){const nodes=Object.keys(G);if(!nodes.length)continue;const near=pt=>nodes.reduce((b,k)=>{const [x,y]=k.split(",").map(Number),d=Math.hypot(x-pt[0],y-pt[1]);return d<b[1]?[k,d]:b},[null,9])[0],P=c=>c.pads.filter(p=>p.net===net).map(p=>padPos(c,p));
			const js=P(J1).map(near),us=P(U5).map(near);
			const dj=src=>{const D={[src]:0},Q=[[0,src]];while(Q.length){Q.sort((a,b)=>a[0]-b[0]);const [d,u]=Q.shift();if(d>D[u])continue;for(const [v,w] of G[u]||[])if(d+w<(D[v]??1e9)){D[v]=d+w;Q.push([d+w,v])}}return D};
			for(const j of js){const D=dj(j);stub=Math.max(stub,Math.min(...us.map(u=>D[u]??30)))}}
		pen+=25*stub;info.stub=+stub.toFixed(2);
		return {pen,info}})();
	const nl=n=>r.tracks.filter(t=>t.net===n).reduce((q,t)=>q+Math.hypot(t.a[0]-t.b[0],t.a[1]-t.b[1]),0),lp=nl("USB_D_P"),ln=nl("USB_D_N"),aboveJ1=r.tracks.reduce((q,t)=>q+(t.a[1]<6.7||t.b[1]<6.7?Math.hypot(t.a[0]-t.b[0],t.a[1]-t.b[1]):0),0),pen=process.env.REVIEW?rv.pen:process.env.USBPEN?(4*(lp+ln)+30*Math.abs(lp-ln)+30*aboveJ1):0;
	const bad=CHECKS.filter(k=>v[k]?.length);
	return {r,row:{incompleteNets:inc,vias:r.vias.length,lengthMm:+len.toFixed(2),groupBottom:+bot.toFixed(2),validationErrors:bad,review:rv.info,usbP:+lp.toFixed(2),usbN:+ln.toFixed(2),aboveJ1:+aboveJ1.toFixed(2),score:+((bad.length?1e6:0)+pen+(process.env.TOPONLY?1e5*r.vias.length:0)+(process.env.REVIEW?20000:1000)*inc+len+VW*r.vias.length+SW*(bot-8.05)).toFixed(2)}};
}
function main(){
	const out=process.argv[2]||"0116-103-rebuild-step5-via-reduced",SHARE=process.argv[3]!=="off",VW=+(process.argv[4]||20);
	const base=JSON.parse(fs.readFileSync(path.join(__dirname,process.env.BASE||"0116-101-rebuild-step3-original-u2","pcb-14.8-rgb-model.json"),"utf8")),pool=[];if(TPL){const u=base.components.find(c=>c.ref==="U5");u.x=7.4;u.y=+(process.env.UY||11.3);u.a=0;FIXED=TPL.build(base)}if(process.env.U2Y)base.components.find(c=>c.ref==="U2").y=+process.env.U2Y;
	for(const seed of Array.from({length:+(process.env.SEEDS||10)},(_,i)=>i+1)){
		const R=rng(seed),M=JSON.parse(JSON.stringify(base)),b=Object.fromEntries(M.components.map(c=>[c.ref,c]));
		let ok=true;if(process.env.CLEARINIT)for(const r of PARTS)b[r].y=300;for(const r of (process.env.KEEPINIT?[]:PARTS)){let f=false;for(let t=0;t<20000&&!f;t++){b[r].x=Math.round((XL+1+R()*(XR-XL-2))*4)/4;b[r].y=Math.round((8.6+R()*Math.max(1,Math.min(+(process.env.YR||5),YMAX-9)))*4)/4;b[r].a=(r==="D1"&&process.env.D1H?[0,180]:[0,90,180,270])[Math.floor(R()*(r==="D1"&&process.env.D1H?2:4))];f=legal(M,b,r)}if(!f){ok=false;if(process.env.DEBUGINIT)console.log("init fail",seed,r);break}}
		if(!ok)continue;
		let cur=cost(M,b);const N=40000;let acc=0;
		for(let i=0;i<N;i++){
			const T=1.2*Math.pow(.02,i/N),r=PARTS[Math.floor(R()*PARTS.length)],c=b[r],o=[c.x,c.y,c.a];
			if(R()<.75){const st=[-1,-.5,-.25,.25,.5,1];c.x+=st[Math.floor(R()*6)]*(R()<.6?1:0);c.y+=st[Math.floor(R()*6)]*(R()<.6?1:0)}else c.a=(r==="D1"&&process.env.D1H)?(c.a+180)%360:(c.a+[90,180,270][Math.floor(R()*3)])%360;
			if((c.x===o[0]&&c.y===o[1]&&c.a===o[2])||!legal(M,b)){[c.x,c.y,c.a]=o;continue}
			const n=cost(M,b);if(n<=cur||R()<Math.exp((cur-n)/T)){cur=n;acc++;if(i>N*.5&&acc%40===0)pool.push({cost:n,pose:PARTS.map(r=>[b[r].x,b[r].y,b[r].a])})}else [c.x,c.y,c.a]=o;
		}
		pool.push({cost:cur,pose:PARTS.map(r=>[b[r].x,b[r].y,b[r].a])});console.log("seed",seed,"cost",cur.toFixed(2));
	}
	pool.sort((a,b)=>a.cost-b.cost);const picked=[],seen=new Set();
	for(const p of pool){const k=JSON.stringify(p.pose);if(seen.has(k))continue;seen.add(k);if(picked.every(q=>q.pose.reduce((s,v,i)=>s+Math.abs(v[0]-p.pose[i][0])+Math.abs(v[1]-p.pose[i][1])+(v[2]!==p.pose[i][2]?1:0),0)>1.5))picked.push(p);if(picked.length>=+(process.env.NPICK||40))break}
	console.log("pool",pool.length,"routing",picked.length);
	const rows=[];let best=null;
	for(const p of picked){
		const M=JSON.parse(JSON.stringify(base));PARTS.forEach((r,i)=>{const c=M.components.find(c=>c.ref===r);[c.x,c.y,c.a]=p.pose[i]});
		const e=evaluate(M,SHARE,VW);rows.push({proxyCost:+p.cost.toFixed(2),poses:Object.fromEntries(PARTS.map((r,i)=>[r,p.pose[i]])),...e.row});console.log(JSON.stringify(e.row));
		if(!best||e.row.score<best.row.score)best={model:M,r:e.r,row:e.row};
	}
	fs.writeFileSync(path.join(__dirname,out+"-search.json"),JSON.stringify({schemaVersion:1,note:"焼きなまし10系統×40000手の上位を配線して比較。score=1000×未接続ネット数+配線長+ビア重み×ビア+4×(群の下端-8.05)。",rows},null,"\t")+"\n");
	writeCandidate({t:{model:best.model},r:best.r,row:{step:out,...best.row,fixed:["J1","U2"],xRangeFromCenter:[-5.08,5.08]}},path.join(__dirname,out));
	gridImages(path.join(__dirname,out));
	console.log("BEST",JSON.stringify(best.row),best.model.components.map(c=>[c.ref,c.x,c.y,c.a].join(" ")).join("; "));
}
main();
