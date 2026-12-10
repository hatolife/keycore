// 0116: 2端子受動部品（C/R）の向きを90度刻みで変え、同ネット端子への近さ（暫定指標）で候補を選び、全体再配線でビア数・配線長・接続数を比較して採否を決める。現行PCBは変更しない。製造不可。
const fs=require("node:fs"),path=require("node:path");
const {routeModel}=require("./route-rgb-draft.cjs"),{auditRouting}=require("./audit-routing-0116.cjs"),{portGapViolations,courtyard,bands}=require("./port-gap-0116.cjs"),{writeCandidate}=require("./u1-port-clear-0116.cjs");
const SRC=process.argv[2]||"0116-089-u1-port-clear-candidate",HALF=.9,FIXED=new Set(["X1","C22","C23","R14","R3","R4","L1"]);
const CHECKS=["shorts","clearanceViolations","viaSpacing","viaInPad","keepoutViolations","outside"];
const rot=(x,y,a)=>{const t=-a*Math.PI/180;return [x*Math.cos(t)-y*Math.sin(t),x*Math.sin(t)+y*Math.cos(t)]};
const padAt=(c,p,a=c.a)=>{const v=rot(p.x,p.y,a);return [c.x+v[0],c.y+v[1]]};
function movable(M){return M.components.filter(c=>/^[CR]\d+$/.test(c.ref)&&c.pads.length===2&&c.y<M.cut&&!FIXED.has(c.ref))}
function proxy(M,c,a){
	// 各端子から、他部品の同ネット端子のうち最も近いものまでの距離の合計（GNDは面接続のため重みを下げる）。
	let s=0;
	for(const p of c.pads){
		const q=padAt(c,p,a);let best=Infinity;
		for(const o of M.components)if(o!==c)for(const r of o.pads)if(r.net===p.net){const w=padAt(o,r);best=Math.min(best,Math.hypot(q[0]-w[0],q[1]-w[1]))}
		if(best<Infinity)s+=best*(p.net==="GND"?.3:1);
	}
	return s;
}
function legal(M,c,a){
	// 向き変更後の暫定実装領域が他部品・ポート帯・基板外形と干渉しないか。
	const t={...c,a},b=courtyard(t),bd=bands(M,HALF);if(b[0]<bd.leftX||b[2]>bd.rightX||b[1]<.25)return false;
	const hit=(u,v)=>Math.min(u[2],v[2])-Math.max(u[0],v[0])>.05&&Math.min(u[3],v[3])-Math.max(u[1],v[1])>.05;
	return !M.components.some(o=>o!==c&&o.area&&!["J2","J3"].includes(o.ref)&&hit(b,courtyard(o)));
}
function evaluate(M){
	const r=routeModel(M,null,0,null,false,{protectCrystal:true,portGaps:true}),v=r.validation,pv=portGapViolations(M,r,HALF);
	const len=r.tracks.reduce((s,t)=>s+Math.hypot(t.a[0]-t.b[0],t.a[1]-t.b[1]),0);
	return {r,row:{nonGroundComplete:v.nonGroundComplete,minRemaining:v.minRemaining,vias:r.vias.length,lengthMm:+len.toFixed(1),segments:r.tracks.length,crystalIntrusions:auditRouting(M,r).crystalSignalIntrusions.length,portViolations:pv.components.length+pv.tracks.length+pv.vias.length,validationErrors:CHECKS.filter(k=>v[k]?.length)}};
}
const clean=e=>!e.row.portViolations&&!e.row.validationErrors.length&&!e.row.crystalIntrusions;
const better=(a,b)=>a.nonGroundComplete!==b.nonGroundComplete?a.nonGroundComplete>b.nonGroundComplete:a.minRemaining!==b.minRemaining?a.minRemaining<b.minRemaining:a.vias!==b.vias?a.vias<b.vias:a.lengthMm<b.lengthMm-1;
function main(){
	const base=JSON.parse(fs.readFileSync(path.join(__dirname,SRC,"pcb-14.8-rgb-model.json"),"utf8")),log=[];
	// 1. 暫定指標で向き候補を列挙する。
	const props=[];
	for(const c of movable(base)){
		const cur=proxy(base,c,c.a);let bestA=c.a,bestS=cur;
		for(const d of [90,180,270]){const a=(c.a+d)%360;if(!legal(base,c,a))continue;const s=proxy(base,c,a);if(s<bestS-.3){bestS=s;bestA=a}}
		if(bestA!==c.a)props.push({ref:c.ref,from:c.a,to:bestA,gain:+(cur-bestS).toFixed(2)});
	}
	props.sort((a,b)=>b.gain-a.gain);console.log("proposals",props.length,JSON.stringify(props));
	// 2. 基準と、全提案の一括適用を再配線で比較する。
	const apply=(M,list)=>{for(const p of list)M.components.find(c=>c.ref===p.ref).a=p.to;return M};
	let cur={model:JSON.parse(JSON.stringify(base))};Object.assign(cur,evaluate(cur.model));log.push({step:"baseline",...cur.row});console.log("baseline",JSON.stringify(cur.row));
	const all=apply(JSON.parse(JSON.stringify(base)),props),eAll=evaluate(all);eAll.model=all;log.push({step:"all-proposals",applied:props.map(p=>p.ref),...eAll.row});console.log("all",JSON.stringify(eAll.row));
	if(clean(eAll)&&better(eAll.row,cur.row))cur=eAll;
	// 3. 部品ごとに1つずつ貪欲に採否を決める（利得の大きい順）。
	const applied=cur===eAll?props.slice():[];
	for(const p of (cur===eAll?[]:props)){
		const M=JSON.parse(JSON.stringify(cur.model));M.components.find(c=>c.ref===p.ref).a=p.to;
		const e=evaluate(M);e.model=M;const ok=clean(e)&&better(e.row,cur.row);log.push({step:"single",ref:p.ref,from:p.from,to:p.to,gain:p.gain,accepted:ok,...e.row});console.log(p.ref,p.from,"->",p.to,ok?"ACCEPT":"reject",JSON.stringify(e.row));
		if(ok){cur=e;applied.push(p)}
	}
	fs.writeFileSync(path.join(__dirname,"0116-094-passive-rotation-study.json"),JSON.stringify({schemaVersion:1,source:SRC,note:"2端子受動部品の向き変更。暫定指標は同ネット最寄り端子距離（GND重み0.3）。空配線から再配線。採用なし、正式DRC未実施。",proposals:props,steps:log,accepted:applied},null,"\t")+"\n");
	writeCandidate({t:{model:cur.model},r:cur.r,row:{...cur.row,rotations:applied}},path.join(__dirname,"0116-093-passive-rotation-candidate"));console.log("DONE",JSON.stringify({...cur.row,accepted:applied.map(p=>p.ref+":"+p.from+"->"+p.to)}));
}
main();
