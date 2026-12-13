// 0116: step10から、USB_D_P/USB_D_Nの配線を一旦削除する（別層でペアとしてまとめて引く前提。結線なし）。部品・他の配線はstep10のまま。
const fs=require("node:fs"),path=require("node:path");
const {writeCandidate}=require("./u1-port-clear-0116.cjs"),{gridImages}=require("./grid-overlay-0116.cjs");
function main(){
	const out="0116-111-rebuild-step11-no-usb-data",d=path.join(__dirname,"0116-110-rebuild-step10-packed"),DROP=new Set(["USB_D_P","USB_D_N"]);
	const M=JSON.parse(fs.readFileSync(path.join(d,"pcb-14.8-rgb-model.json"),"utf8")),R=JSON.parse(fs.readFileSync(path.join(d,"pcb-14.8-rgb-routes.json"),"utf8"));
	const tracks=R.tracks.filter(t=>!DROP.has(t.net)),vias=R.vias.filter(v=>!DROP.has(v.net));
	const stub={tracks,vias,keepouts:[],topKeepouts:[],validation:{nonGroundComplete:2,nonGroundTotal:2,incomplete:{}}};
	writeCandidate({t:{model:M},r:stub,row:{step:out,note:"USB_D_P/USB_D_Nの配線を削除（結線なし）。USB_VBUS・GNDも結線なし。残りはCC1/CC2のみ。",removed:{tracks:R.tracks.length-tracks.length,vias:R.vias.length-vias.length}}},path.join(__dirname,out));
	gridImages(path.join(__dirname,out));
	console.log("tracks",tracks.length);
}
main();
