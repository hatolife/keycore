// 0116: 白紙再作成の各段階を生成する。基板外形と、固定した部品だけを持つモデルを作り、PCB/SVG/PNGを出力する。製造不可。
// 使い方: node rebuild-step-0116.cjs 出力ディレクトリ 部品参照,... （起点モデルから指定部品だけを残す）
const fs=require("node:fs"),path=require("node:path");
const {writeCandidate}=require("./u1-port-clear-0116.cjs");
function main(){
	const [out,refs]=process.argv.slice(2);if(!out||!refs)throw Error("Usage: node rebuild-step-0116.cjs OUT_DIR REF,REF...");
	const src=JSON.parse(fs.readFileSync(path.join(__dirname,"0116-097-l1-channel-wide-candidate","pcb-14.8-rgb-model.json"),"utf8")),keep=new Set(refs.split(","));
	const model={...src,components:src.components.filter(c=>keep.has(c.ref))};
	for(const r of keep)if(!model.components.some(c=>c.ref===r))throw Error("unknown ref "+r);
	const route={tracks:[],vias:[],keepouts:[],topKeepouts:[],validation:{nonGroundComplete:0,nonGroundTotal:0,incomplete:{}}};
	writeCandidate({t:{model},r:route,row:{step:out,fixed:[...keep],note:"白紙再作成。外形と固定部品のみ。配線なし。"}},path.join(__dirname,out));
	console.log(model.components.map(c=>[c.ref,c.x,c.y,c.a].join(" ")).join("; "),"board",model.width,"x",model.length,"cut",model.cut);
}
main();
