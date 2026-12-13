// 0116: step13から、JP1/TP5/D2(RGB)/C25を当面配置しないため削除する。他の部品・配線はstep13のまま。
const fs=require("node:fs"),path=require("node:path");
const {writeCandidate}=require("./u1-port-clear-0116.cjs"),{gridImages}=require("./grid-overlay-0116.cjs");
function main(){
	const out="0116-114-rebuild-step14-removed-4",d=path.join(__dirname,"0116-113-rebuild-step13-neighbors"),DROP=new Set(["JP1","TP5","D2","C25"]);
	const M=JSON.parse(fs.readFileSync(path.join(d,"pcb-14.8-rgb-model.json"),"utf8")),R=JSON.parse(fs.readFileSync(path.join(d,"pcb-14.8-rgb-routes.json"),"utf8"));
	M.components=M.components.filter(c=>!DROP.has(c.ref));
	const stub={tracks:R.tracks,vias:R.vias,keepouts:[],topKeepouts:[],validation:{nonGroundComplete:2,nonGroundTotal:2,incomplete:{}}};
	writeCandidate({t:{model:M},r:stub,row:{step:out,note:"JP1/TP5/D2/C25を削除。配線はCC1/CC2のみ。",removed:[...DROP]}},path.join(__dirname,out));
	gridImages(path.join(__dirname,out));
	console.log(M.components.map(c=>c.ref).join(","));
}
main();
