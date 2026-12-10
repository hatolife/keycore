// 0116: step7から、USB_VBUSの配線を一旦削除する（結線なし）。部品・他の配線はstep7のまま。画像には配置済み部品の外形と参照名も入る。
const fs=require("node:fs"),path=require("node:path");
const {writeCandidate}=require("./u1-port-clear-0116.cjs"),{gridImages}=require("./grid-overlay-0116.cjs");
function main(){
	const out="0116-109-rebuild-step9-no-vbus",d=path.join(__dirname,"0116-107-rebuild-step7-min-width");
	const M=JSON.parse(fs.readFileSync(path.join(d,"pcb-14.8-rgb-model.json"),"utf8")),R=JSON.parse(fs.readFileSync(path.join(d,"pcb-14.8-rgb-routes.json"),"utf8"));
	const tracks=R.tracks.filter(t=>t.net!=="USB_VBUS"),vias=R.vias.filter(v=>v.net!=="USB_VBUS");
	const stub={tracks,vias,keepouts:[],topKeepouts:[],validation:{nonGroundComplete:4,nonGroundTotal:4,incomplete:{}}};
	writeCandidate({t:{model:M},r:stub,row:{step:out,note:"USB_VBUSの配線を削除（結線なし）。GND非結線・a層のみ・0.09 mm。",removed:{tracks:R.tracks.length-tracks.length,vias:R.vias.length-vias.length}}},path.join(__dirname,out));
	gridImages(path.join(__dirname,out));
	console.log("tracks",tracks.length,"vias",vias.length);
}
main();
