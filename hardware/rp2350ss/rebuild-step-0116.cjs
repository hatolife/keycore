// 0116: 白紙再作成の各段階を生成する。基板外形と、固定した部品だけを持つモデルを作り、PCB/SVG/PNGを出力する。製造不可。
// 使い方: node rebuild-step-0116.cjs 出力ディレクトリ 部品参照,... [上書き JSON 例 {"U2":[5.25,18.75,270]}]
// 部品は「元の配置」（0116-097-l1-channel-wide-candidate）の位置に置き、上書き指定した部品だけ動かす。x範囲は基板中心基準[-5.08,5.08]。
const fs=require("node:fs"),path=require("node:path");
const {writeCandidate}=require("./u1-port-clear-0116.cjs"),{gridImages}=require("./grid-overlay-0116.cjs"),{courtyard}=require("./port-gap-0116.cjs");
function main(){
	const [out,refs,over]=process.argv.slice(2),ov=over?JSON.parse(over):{};if(!out||!refs)throw Error("Usage: node rebuild-step-0116.cjs OUT_DIR REF,REF...");
	const src=JSON.parse(fs.readFileSync(path.join(__dirname,"0116-097-l1-channel-wide-candidate","pcb-14.8-rgb-model.json"),"utf8")),keep=new Set(refs.split(","));
	const model={...src,components:src.components.filter(c=>keep.has(c.ref))};
	for(const r of keep)if(!model.components.some(c=>c.ref===r))throw Error("unknown ref "+r);
	for(const [r,p] of Object.entries(ov)){const c=model.components.find(c=>c.ref===r);if(!c)throw Error("override of unplaced "+r);[c.x,c.y,c.a]=p}
	// x範囲（基板中心±5.08 mm）と部品同士の干渉を検査する。
	const XL=model.width/2-5.08,XR=model.width/2+5.08,hit=(u,v)=>Math.min(u[2],v[2])-Math.max(u[0],v[0])>.05&&Math.min(u[3],v[3])-Math.max(u[1],v[1])>.05,cy=model.components.map(c=>[c.ref,courtyard(c)]);
	for(const [r,b] of cy)if(r!=="J1"&&(b[0]<XL-1e-9||b[2]>XR+1e-9))throw Error("x range violation "+r+" "+b.map(v=>v.toFixed(2)));
	for(let i=0;i<cy.length;i++)for(let j=i+1;j<cy.length;j++)if(hit(cy[i][1],cy[j][1]))throw Error("overlap "+cy[i][0]+"/"+cy[j][0]);
	const route={tracks:[],vias:[],keepouts:[],topKeepouts:[],validation:{nonGroundComplete:0,nonGroundTotal:0,incomplete:{}}};
	writeCandidate({t:{model},r:route,row:{step:out,fixed:[...keep],note:"白紙再作成。外形と固定部品のみ。配線なし。"}},path.join(__dirname,out));
	gridImages(path.join(__dirname,out));
	console.log(model.components.map(c=>[c.ref,c.x,c.y,c.a].join(" ")).join("; "),"board",model.width,"x",model.length,"cut",model.cut);
}
main();
