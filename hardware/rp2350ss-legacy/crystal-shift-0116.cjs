// 0116: 水晶群（X1/C22/C23/R14）を平行移動し、保護領域有効の全体再配線で完了ネット数と侵入を比較する。採否判断用、現行PCBは変更しない。
const fs=require("node:fs"),path=require("node:path");
const {routeModel}=require("./route-rgb-draft.cjs"),{auditRouting}=require("./audit-routing-0116.cjs");
const GROUP=["X1","C22","C23","R14"];
function main(){
	const base=require("./pcb-14.8-rgb-model.json"),rows=[];
	for(let dx=-1;dx<=1.001;dx+=.5)for(let dy=-1.5;dy<=1.501;dy+=.5){
		const M=JSON.parse(JSON.stringify(base));
		for(const c of M.components)if(GROUP.includes(c.ref)){c.x=+(c.x+dx).toFixed(3);c.y=+(c.y+dy).toFixed(3)}
		const clash=overlaps(M);
		if(clash.length){rows.push({dx,dy,legal:false,clash});continue}
		const r=routeModel(M,null,0,null,false,{protectCrystal:true}),a=auditRouting(M,r);
		rows.push({dx,dy,legal:true,nonGroundComplete:r.validation.nonGroundComplete,minRemaining:r.validation.minRemaining,crystalIntrusions:a.crystalSignalIntrusions.length,segments:r.tracks.length,vias:r.vias.length});
	}
	fs.writeFileSync(path.join(__dirname,"0116-085-crystal-shift-study.json"),JSON.stringify({schemaVersion:1,note:"provisional courtyards; full reroute from empty with protectCrystal; not adopted; no formal DRC",rows},null,"\t")+"\n");
	for(const x of rows)console.log(x.dx,x.dy,x.legal?[x.nonGroundComplete,x.minRemaining,x.crystalIntrusions].join(" "):"clash "+x.clash.join());
}
function overlaps(M){
	// 回転後の実装領域を有向矩形とし、分離軸定理で移動部品と固定部品・基板外形の重なりを検出する。群内の相対位置は不変のため検査しない。
	const poly=c=>{const t=-c.a*Math.PI/180,r=(x,y)=>[c.x+x*Math.cos(t)-y*Math.sin(t),c.y+x*Math.sin(t)+y*Math.cos(t)];return [[c.area[0],c.area[1]],[c.area[2],c.area[1]],[c.area[2],c.area[3]],[c.area[0],c.area[3]]].map(v=>r(...v))};
	const hit=(a,b)=>{for(const p of [a,b])for(let i=0;i<4;i++){const q=p[(i+1)%4],n=[q[1]-p[i][1],p[i][0]-q[0]],pr=s=>s.map(v=>v[0]*n[0]+v[1]*n[1]),A=pr(a),B=pr(b);if(Math.max(...A)<=Math.min(...B)+1e-9||Math.max(...B)<=Math.min(...A)+1e-9)return false}return true};
	const out=[];
	for(const m of M.components.filter(c=>GROUP.includes(c.ref)&&c.area)){
		const a=poly(m);if(a.some(v=>v[0]<.2||v[0]>M.width-.2))out.push(m.ref+":edge");
		for(const c of M.components)if(c.area&&!GROUP.includes(c.ref)&&hit(a,poly(c)))out.push(m.ref+"/"+c.ref);
	}
	return out;
}
main();
