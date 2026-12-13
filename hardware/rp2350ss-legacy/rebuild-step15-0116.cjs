// 0116: (step15用に環境変数で調整可) step12の配置済み部品（U2以外）に直接つながる未配置部品（GND以外のネットを共有、J2/J3除く）を、焼きなましで近傍に詰めて置く。配線は追加しない。
// 元の位置（0116-097）は初期値のみ。x範囲[-5.08,5.08]、部品干渉なし、既存配線（CC1/CC2）との離隔を守る。製造不可。
const fs=require("node:fs"),path=require("node:path");
const {writeCandidate}=require("./u1-port-clear-0116.cjs"),{gridImages}=require("./grid-overlay-0116.cjs"),{courtyard}=require("./port-gap-0116.cjs");
const XC=7.4,XL=XC-5.08,XR=XC+5.08,SKIP=new Set(["J2","J3"]),CLR=.1;
const rot=(x,y,a)=>{const t=-a*Math.PI/180;return [x*Math.cos(t)-y*Math.sin(t),x*Math.sin(t)+y*Math.cos(t)]};
const hit=(u,v,m=.05)=>Math.min(u[2],v[2])-Math.max(u[0],v[0])>m&&Math.min(u[3],v[3])-Math.max(u[1],v[1])>m;
const padPos=(c,p)=>{const v=rot(p.x,p.y,c.a);return [c.x+v[0],c.y+v[1]]};
function padBoxes(c){return c.pads.map(p=>{const [dx,dy]=rot(p.x,p.y,c.a),q=((c.a%180)+180)%180===90,w=q?p.h:p.w,h=q?p.w:p.h;return [c.x+dx-w/2,c.y+dy-h/2,c.x+dx+w/2,c.y+dy+h/2]})}
function rng(seed){let s=seed>>>0;return ()=>{s=(s+0x6D2B79F5)>>>0;let t=s;t=Math.imul(t^t>>>15,t|1);t^=t+Math.imul(t^t>>>7,t|61);return ((t^t>>>14)>>>0)/4294967296}}
function mst(pts){if(pts.length<2)return 0;const used=[0],d=pts.map(p=>Math.hypot(p[0]-pts[0][0],p[1]-pts[0][1]));d[0]=Infinity;let s=0;for(let k=1;k<pts.length;k++){let j=-1;for(let i=0;i<pts.length;i++)if(!used.includes(i)&&(j<0||d[i]<d[j]))j=i;s+=d[j];used.push(j);for(let i=0;i<pts.length;i++)if(!used.includes(i))d[i]=Math.min(d[i],Math.hypot(pts[i][0]-pts[j][0],pts[i][1]-pts[j][1]))}return s}
function main(){
	const out=process.env.OUT||"0116-113-rebuild-step13-neighbors",d=path.join(__dirname,"0116-112-rebuild-step12-packed2");
	const M=JSON.parse(fs.readFileSync(path.join(d,"pcb-14.8-rgb-model.json"),"utf8")),YMAX=+(process.env.YMAX||62.25),R=JSON.parse(fs.readFileSync(path.join(d,"pcb-14.8-rgb-routes.json"),"utf8"));
	const src=JSON.parse(fs.readFileSync(path.join(__dirname,"0116-097-l1-channel-wide-candidate","pcb-14.8-rgb-model.json"),"utf8")),have=new Set(M.components.map(c=>c.ref));
	// 配置済み部品（U2除く）とGND/NC以外のネットを共有する未配置部品を抽出する。
	const placedNets=new Set();for(const c of M.components)if(c.ref!=="U2")for(const p of c.pads)if(p.net!=="GND"&&p.net!=="NC")placedNets.add(p.net);
	const ONLY=process.env.ADD?new Set(process.env.ADD.split(",")):null;if(process.env.DROP)M.components=M.components.filter(c=>!process.env.DROP.split(",").includes(c.ref));const add=[];for(const c of src.components){if(have.has(c.ref)||SKIP.has(c.ref))continue;if(ONLY?ONLY.has(c.ref):c.pads.some(p=>placedNets.has(p.net)))add.push(JSON.parse(JSON.stringify(c)))}
	console.log("neighbors",add.map(c=>c.ref).join(","));
	const fixed=[...M.components],all=[...fixed,...add],isNew=new Set(add.map(c=>c.ref));
	const legal=c=>{const b=courtyard(c);if(b[0]<XL-1e-9||b[2]>XR+1e-9||b[1]<.25||b[3]>YMAX)return false;for(const o of all)if(o!==c&&hit(b,courtyard(o)))return false;for(const t of R.tracks){const w=t.width/2+CLR,bb=[Math.min(t.a[0],t.b[0])-w,Math.min(t.a[1],t.b[1])-w,Math.max(t.a[0],t.b[0])+w,Math.max(t.a[1],t.b[1])+w];for(const p of padBoxes(c))if(hit(p,bb,0))return false}return true};
	// 重み付きネット長（新規部品に関わるネットのみ）。GND/NCは除く。
	const WT={USB_D_P:3,USB_D_N:3,USB_VBUS:1.5,"5V_SYS":1.5,VBUS_SENSE:1};
	function cost(){let s=0;const nets={};for(const c of all)for(const p of c.pads)if(p.net!=="GND"&&p.net!=="NC")(nets[p.net]??=[]).push([padPos(c,p),c.ref]);
		for(const [n,l] of Object.entries(nets)){if(!l.some(q=>isNew.has(q[1])))continue;s+=(WT[n]??1)*mst(l.map(q=>q[0]))}
		let bot=0;for(const c of add){const b=courtyard(c);bot=Math.max(bot,b[3]);s+=.3*b[3]}
		return s+4*bot}
	let best=null;
	for(let seed=1;seed<=12;seed++){
		const Rn=rng(seed);
		// 初期化: 元位置を中心にランダム探索で合法位置へ。
		const orig=add.map(c=>[c.x,c.y,c.a]);let ok=true;
		for(const c of add){let f=false;for(let t=0;t<30000&&!f;t++){c.x=Math.round((XL+1+Rn()*(XR-XL-2))*4)/4;c.y=Math.round((9+Rn()*Math.max(1,Math.min(YMAX-9,seed%2?30:12)))*4)/4;c.a=[0,90,180,270][Math.floor(Rn()*4)];f=legal(c)}if(!f){ok=false;break}}
		if(!ok)continue;
		let cur=cost();const N=25000;
		for(let i=0;i<N;i++){
			const T=2*Math.pow(.01,i/N),c=add[Math.floor(Rn()*add.length)],o=[c.x,c.y,c.a];
			if(Rn()<.75){const st=[-2,-1,-.5,-.25,.25,.5,1,2];if(Rn()<.7)c.x+=st[Math.floor(Rn()*8)];if(Rn()<.7)c.y+=st[Math.floor(Rn()*8)]}else c.a=(c.a+[90,180,270][Math.floor(Rn()*3)])%360;
			if((c.x===o[0]&&c.y===o[1]&&c.a===o[2])||!legal(c)){[c.x,c.y,c.a]=o;continue}
			const n=cost();if(n<=cur||Rn()<Math.exp((cur-n)/T))cur=n;else [c.x,c.y,c.a]=o;
		}
		console.log("seed",seed,"cost",cur.toFixed(2));
		if(!best||cur<best.cost)best={cost:cur,pose:add.map(c=>[c.x,c.y,c.a])};
	}
	add.forEach((c,i)=>{[c.x,c.y,c.a]=best.pose[i]});M.components=all;
	const stub={tracks:R.tracks,vias:R.vias,keepouts:[],topKeepouts:[],validation:{nonGroundComplete:2,nonGroundTotal:2,incomplete:{}}};
	writeCandidate({t:{model:M},r:stub,row:{step:out,note:"step12の配置にU2以外へ直接つながる部品を追加配置。配線はstep12のまま（CC1/CC2のみ）。",added:add.map(c=>c.ref)}},path.join(__dirname,out));
	gridImages(path.join(__dirname,out));
	console.log(add.map(c=>[c.ref,c.x,c.y,c.a].join(" ")).join("; "),"bottom",Math.max(...add.map(c=>courtyard(c)[3])).toFixed(2));
}
main();
