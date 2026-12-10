// 0116: 白紙再作成step2。J1に直接つながる部品（U5/D1/R1/R2/C3/R9）だけを、x∈[-5.08,5.08]（基板中心基準）に配置する。配線なし。製造不可。
const fs=require("node:fs"),path=require("node:path");
const {writeCandidate}=require("./u1-port-clear-0116.cjs"),{courtyard}=require("./port-gap-0116.cjs");
const PARTS=["U5","D1","R1","R2","C3","R9"],XC=7.4,XL=XC-5.08,XR=XC+5.08,WEIGHT={USB_D_P:3,USB_D_N:3};
const rot=(x,y,a)=>{const t=-a*Math.PI/180;return [x*Math.cos(t)-y*Math.sin(t),x*Math.sin(t)+y*Math.cos(t)]};
const padPos=(c,p)=>{const v=rot(p.x,p.y,c.a);return [c.x+v[0],c.y+v[1]]};
function rng(seed){let s=seed>>>0;return ()=>{s=(s+0x6D2B79F5)>>>0;let t=s;t=Math.imul(t^t>>>15,t|1);t^=t+Math.imul(t^t>>>7,t|61);return ((t^t>>>14)>>>0)/4294967296}}
function mst(pts){if(pts.length<2)return 0;const used=[0],d=pts.map(p=>Math.hypot(p[0]-pts[0][0],p[1]-pts[0][1]));d[0]=Infinity;let s=0;for(let k=1;k<pts.length;k++){let j=-1;for(let i=0;i<pts.length;i++)if(!used.includes(i)&&(j<0||d[i]<d[j]))j=i;s+=d[j];used.push(j);for(let i=0;i<pts.length;i++)if(!used.includes(i))d[i]=Math.min(d[i],Math.hypot(pts[i][0]-pts[j][0],pts[i][1]-pts[j][1]))}return s}
function cost(M,by){
	// 重み付き最小全域木（GND以外）＋J1側へ寄せる弱いバイアス＋0.3 mm未満の詰まり罰則。
	const nets={};for(const c of M.components)for(const p of c.pads)if(p.net!=="GND"&&p.net!=="NC")(nets[p.net]??=[]).push(padPos(c,p));
	let s=0;for(const [n,l] of Object.entries(nets))s+=(WEIGHT[n]??1)*mst(l);
	for(const r of PARTS)s+=.1*by[r].y;
	const cy=M.components.map(c=>[c.ref,courtyard(c)]);
	for(let i=0;i<cy.length;i++)for(let j=i+1;j<cy.length;j++){const a=cy[i][1],b=cy[j][1],sep=Math.max(a[0]-b[2],b[0]-a[2],a[1]-b[3],b[1]-a[3]);if(sep<.3)s+=.5*(.3-sep)}
	return s;
}
function legal(M,by){
	const hit=(u,v)=>Math.min(u[2],v[2])-Math.max(u[0],v[0])>.05&&Math.min(u[3],v[3])-Math.max(u[1],v[1])>.05;
	for(const r of PARTS){const b=courtyard(by[r]);if(b[0]<XL||b[2]>XR||b[1]<.25)return false;for(const o of M.components)if(o!==by[r]&&hit(b,courtyard(o)))return false}
	return true;
}
function main(){
	const out=process.argv[2]||"0116-100-rebuild-step2-usbc-parts";
	const src=JSON.parse(fs.readFileSync(path.join(__dirname,"0116-099-rebuild-step1-j1","pcb-14.8-rgb-model.json"),"utf8")),full=JSON.parse(fs.readFileSync(path.join(__dirname,"0116-097-l1-channel-wide-candidate","pcb-14.8-rgb-model.json"),"utf8"));
	const model={...src,components:[...src.components,...PARTS.map(r=>JSON.parse(JSON.stringify(full.components.find(c=>c.ref===r))))]};
	const by=Object.fromEntries(model.components.map(c=>[c.ref,c]));
	// 初期配置はJ1の下に横並びにして合法にする。
	let x=XL+.6;for(const r of PARTS){by[r].x=x;by[r].y=12;by[r].a=0;x+=1.9}
	let best=null;
	for(const seed of [1,2,3,4,5,6,7,8]){
		const R=rng(seed),M=JSON.parse(JSON.stringify(model)),b=Object.fromEntries(M.components.map(c=>[c.ref,c]));
		// 初期姿勢を合法な位置へ散らす（失敗したら次の試行）。
		let ok=false;for(let t=0;t<2000&&!ok;t++){for(const r of PARTS){b[r].x=Math.round((XL+1+R()*(XR-XL-2))*4)/4;b[r].y=Math.round((8.6+R()*5)*4)/4;b[r].a=[0,90,180,270][Math.floor(R()*4)]}ok=legal(M,b)}
		if(!ok)continue;
		let cur=cost(M,b);const N=40000;
		for(let i=0;i<N;i++){
			const T=1*Math.pow(.02,i/N),r=PARTS[Math.floor(R()*PARTS.length)],c=b[r],o=[c.x,c.y,c.a];
			if(R()<.75){const st=[-1,-.5,-.25,.25,.5,1];c.x+=st[Math.floor(R()*6)]*(R()<.6?1:0);c.y+=st[Math.floor(R()*6)]*(R()<.6?1:0)}else c.a=(c.a+[90,180,270][Math.floor(R()*3)])%360;
			if((c.x===o[0]&&c.y===o[1]&&c.a===o[2])||!legal(M,b)){[c.x,c.y,c.a]=o;continue}
			const n=cost(M,b);if(n<=cur||R()<Math.exp((cur-n)/T))cur=n;else [c.x,c.y,c.a]=o;
		}
		console.log("seed",seed,"cost",cur.toFixed(2));
		if(!best||cur<best.cost)best={cost:cur,model:M};
	}
	const route={tracks:[],vias:[],keepouts:[],topKeepouts:[],validation:{nonGroundComplete:0,nonGroundTotal:0,incomplete:{}}};
	writeCandidate({t:{model:best.model},r:route,row:{step:out,parts:PARTS,xRangeFromCenter:[-5.08,5.08],cost:+best.cost.toFixed(2),note:"白紙再作成step2。J1直結部品のみ、配線なし。"}},path.join(__dirname,out));
	console.log(best.model.components.map(c=>[c.ref,c.x,c.y,c.a].join(" ")).join("\n"));
}
main();
