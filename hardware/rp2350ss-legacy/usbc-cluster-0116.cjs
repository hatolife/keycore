// 0116: USB-C周辺（U5/D1/U4/R1/R2/R9/R10/R11/C1/C2/C3/C15/C17）を焼きなましで再配置し、上位案を全体再配線で比較する。
// 目的: U5を左へ、D1を回してU4を上へ、R11/C17/C1を左側へ横置きして通路を作る。現行PCBは変更しない。製造不可。
const fs=require("node:fs"),path=require("node:path");
const {routeModel}=require("./route-rgb-draft.cjs"),{auditRouting}=require("./audit-routing-0116.cjs"),{portGapViolations,courtyard,bands}=require("./port-gap-0116.cjs"),{writeCandidate}=require("./u1-port-clear-0116.cjs");
const SRC=process.argv[2]||"0116-093-passive-rotation-candidate",HALF=.9,OPT={wU4:.3,wU5:.3,tag:"",...JSON.parse(process.argv[3]||"{}")};
const MOV=["U5","D1","U4","R1","R2","R9","R10","R11","C1","C2","C3","C15","C17"];
const WEIGHT={USB_D_P:3,USB_D_N:3,"5V_SYS":1.5,"3V3":.3},CHECKS=["shorts","clearanceViolations","viaSpacing","viaInPad","keepoutViolations","outside"];
const rot=(x,y,a)=>{const t=-a*Math.PI/180;return [x*Math.cos(t)-y*Math.sin(t),x*Math.sin(t)+y*Math.cos(t)]};
const padPos=(c,p)=>{const v=rot(p.x,p.y,c.a);return [c.x+v[0],c.y+v[1]]};
function rng(seed){let s=seed>>>0;return ()=>{s=(s+0x6D2B79F5)>>>0;let t=s;t=Math.imul(t^t>>>15,t|1);t^=t+Math.imul(t^t>>>7,t|61);return ((t^t>>>14)>>>0)/4294967296}}
function mst(pts){
	// Prim法による最小全域木の長さ。
	if(pts.length<2)return 0;const used=[0],d=pts.map(p=>Math.hypot(p[0]-pts[0][0],p[1]-pts[0][1]));let s=0;d[0]=Infinity;
	for(let k=1;k<pts.length;k++){let j=-1;for(let i=0;i<pts.length;i++)if(!used.includes(i)&&(j<0||d[i]<d[j]))j=i;s+=d[j];used.push(j);for(let i=0;i<pts.length;i++)if(!used.includes(i))d[i]=Math.min(d[i],Math.hypot(pts[i][0]-pts[j][0],pts[i][1]-pts[j][1]))}
	return s;
}
function setup(M){
	const by=Object.fromEntries(M.components.map(c=>[c.ref,c])),nets=new Set();
	for(const r of MOV)for(const p of by[r].pads)if(p.net!=="GND"&&p.net!=="NC")nets.add(p.net);
	const netPads={};for(const c of M.components)for(const p of c.pads)if(nets.has(p.net))(netPads[p.net]??=[]).push([c,p]);
	return {by,netPads,bd:bands(M,HALF)};
}
function cost(M,S){
	// 配線長の代理（重み付き最小全域木）と、U4上方・U5左方へのバイアス、部品間の詰まり罰則。
	let s=0;for(const [n,l] of Object.entries(S.netPads))s+=(WEIGHT[n]??1)*mst(l.map(([c,p])=>padPos(c,p)));
	s+=OPT.wU4*S.by.U4.y+OPT.wU5*S.by.U5.x;
	// 利用者指定の目標（U5のX上限・U4のY上限・D1の許容角度）は大きな罰則で誘導する。
	if(OPT.u5xMax!==undefined)s+=20*Math.max(0,S.by.U5.x-OPT.u5xMax);if(OPT.u4yMax!==undefined)s+=20*Math.max(0,S.by.U4.y-OPT.u4yMax);if(OPT.d1Angles&&!OPT.d1Angles.includes(S.by.D1.a))s+=20;
	const cy=M.components.filter(c=>c.area&&c.y<20&&!["J2","J3"].includes(c.ref)).map(c=>[c.ref,courtyard(c)]);
	for(let i=0;i<cy.length;i++)for(let j=i+1;j<cy.length;j++){
		if(!MOV.includes(cy[i][0])&&!MOV.includes(cy[j][0]))continue;
		const a=cy[i][1],b=cy[j][1],sep=Math.max(Math.max(a[0]-b[2],b[0]-a[2]),Math.max(a[1]-b[3],b[1]-a[3]));
		if(sep<.3)s+=.5*(.3-sep);
	}
	return s;
}
function legal(M,S){
	const hit=(u,v)=>Math.min(u[2],v[2])-Math.max(u[0],v[0])>.05&&Math.min(u[3],v[3])-Math.max(u[1],v[1])>.05;
	for(const r of MOV){
		const c=S.by[r],b=courtyard(c);if(b[0]<.25||b[2]>M.width-.25||b[1]<.25)return false;
		if(b[3]>S.bd.y0&&b[1]<S.bd.y1&&(b[0]<S.bd.leftX||b[2]>S.bd.rightX))return false;
		for(const o of M.components)if(o!==c&&o.area&&!["J2","J3"].includes(o.ref)&&hit(b,courtyard(o)))return false;
	}
	return true;
}
function anneal(base,seed,iters){
	const M=JSON.parse(JSON.stringify(base)),S=setup(M),R=rng(seed),pose=()=>MOV.map(r=>[S.by[r].x,S.by[r].y,S.by[r].a]);
	let cur=cost(M,S),keep=[];const T0=1,T1=.02;
	for(let i=0;i<iters;i++){
		const T=T0*Math.pow(T1/T0,i/iters),r=MOV[Math.floor(R()*MOV.length)],c=S.by[r],old=[c.x,c.y,c.a],u=R();
		if(u<.7){const st=[-1,-.5,-.25,.25,.5,1];c.x+=st[Math.floor(R()*6)]*(R()<.5?1:0);c.y+=st[Math.floor(R()*6)]*(R()<.5?1:0)}
		else c.a=(c.a+[90,180,270][Math.floor(R()*3)])%360;
		if((c.x===old[0]&&c.y===old[1]&&c.a===old[2])||!legal(M,S)){[c.x,c.y,c.a]=old;continue}
		const n=cost(M,S);
		if(n<=cur||R()<Math.exp((cur-n)/T)){cur=n;if(i>iters*.6)keep.push({cost:n,pose:pose()})}else [c.x,c.y,c.a]=old;
	}
	return keep;
}
function applyPose(base,pose){const M=JSON.parse(JSON.stringify(base));MOV.forEach((r,i)=>{const c=M.components.find(c=>c.ref===r);[c.x,c.y,c.a]=pose[i]});return M}
function evaluate(M){
	const r=routeModel(M,null,0,null,false,{protectCrystal:true,portGaps:true}),v=r.validation,pv=portGapViolations(M,r,HALF);
	const len=r.tracks.reduce((s,t)=>s+Math.hypot(t.a[0]-t.b[0],t.a[1]-t.b[1]),0);
	return {r,row:{nonGroundComplete:v.nonGroundComplete,minRemaining:v.minRemaining,vias:r.vias.length,lengthMm:+len.toFixed(1),segments:r.tracks.length,crystalIntrusions:auditRouting(M,r).crystalSignalIntrusions.length,portViolations:pv.components.length+pv.tracks.length+pv.vias.length,validationErrors:CHECKS.filter(k=>v[k]?.length)}};
}
const clean=e=>!e.row.portViolations&&!e.row.validationErrors.length&&!e.row.crystalIntrusions;
const better=(a,b)=>a.nonGroundComplete!==b.nonGroundComplete?a.nonGroundComplete>b.nonGroundComplete:a.minRemaining!==b.minRemaining?a.minRemaining<b.minRemaining:a.vias!==b.vias?a.vias<b.vias:a.lengthMm<b.lengthMm-1;
function main(){
	const base=JSON.parse(fs.readFileSync(path.join(__dirname,SRC,"pcb-14.8-rgb-model.json"),"utf8")),rows=[];
	const S0=setup(base);console.log("base cost",cost(base,S0).toFixed(2),"legal",legal(base,S0));
	if(OPT.u5xMax!==undefined||OPT.u4yMax!==undefined||OPT.d1Angles){/* 制約付きでは基準姿勢が違反でも探索開始のため制約を一時無視する */}
	let pool=[];for(const seed of [1,2,3,4,5,6])pool=pool.concat(anneal(base,seed,25000));
	pool.sort((a,b)=>a.cost-b.cost);
	// 重複しない上位候補（姿勢が異なる）を最大10件選ぶ。
	const picked=[],seen=new Set();for(const p of pool){const k=JSON.stringify(p.pose);if(seen.has(k))continue;seen.add(k);if(picked.every(q=>q.pose.reduce((s,v,i)=>s+Math.abs(v[0]-p.pose[i][0])+Math.abs(v[1]-p.pose[i][1]),0)>2))picked.push(p);if(picked.length>=10)break}
	console.log("pool",pool.length,"picked",picked.length);
	const b0=evaluate(JSON.parse(JSON.stringify(base)));rows.push({label:"baseline",...b0.row});console.log("baseline",JSON.stringify(b0.row));
	let best={model:base,r:b0.r,row:b0.row,baseline:true};
	for(const p of picked){
		const M=applyPose(base,p.pose),e=evaluate(M),S=setup(M);
		const row={label:"candidate",proxyCost:+p.cost.toFixed(2),u4:[S.by.U4.x,S.by.U4.y,S.by.U4.a],u5:[S.by.U5.x,S.by.U5.y,S.by.U5.a],poses:Object.fromEntries(MOV.map((r,i)=>[r,p.pose[i]])),...e.row};
		rows.push(row);console.log(JSON.stringify({...row,poses:undefined}));
		if(clean(e)&&better(e.row,best.row))best={model:M,r:e.r,row:e.row};
	}
	fs.writeFileSync(path.join(__dirname,"0116-096-usbc-cluster-study"+OPT.tag+".json"),JSON.stringify({schemaVersion:1,source:SRC,note:"焼きなまし6系統x25000手。代理指標は重み付きMST+U4上/U5左バイアス+詰まり罰則。上位10案を空配線から再配線。採用なし、正式DRC未実施。",rows},null,"\t")+"\n");
	writeCandidate({t:{model:best.model},r:best.r,row:{...best.row,baselineKept:!!best.baseline}},path.join(__dirname,"0116-095-usbc-cluster-candidate"+OPT.tag));
	console.log("DONE",JSON.stringify({...best.row,baselineKept:!!best.baseline}));
}
main();
