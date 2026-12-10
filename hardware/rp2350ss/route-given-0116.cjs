// 0116: 配置済みモデルを配線する。GNDは結線しない（NC扱い）。多層・ビア使用可、幅0.09 mm、U5内部結線（DS4260）使用。
// 使い方: node route-given-0116.cjs 入力ディレクトリ 出力ディレクトリ
const fs=require("node:fs"),path=require("node:path");
const {routeModel}=require("./route-rgb-draft.cjs"),{writeCandidate}=require("./u1-port-clear-0116.cjs"),{gridImages}=require("./grid-overlay-0116.cjs");
const CHECKS=["shorts","clearanceViolations","viaSpacing","viaInPad","keepoutViolations","outside"];
function main(){
	const [inDir,out]=process.argv.slice(2),M=JSON.parse(fs.readFileSync(path.join(__dirname,inDir,"pcb-14.8-rgb-model.json"),"utf8"));
	const RM=JSON.parse(JSON.stringify(M,(k,v)=>k==="net"&&v==="GND"?"NC":v)),r=routeModel(RM,null,0,null,false,{generic:true,usbInternalLinks:true}),v=r.validation;
	for(const t of r.tracks)t.width=.09;
	const len=n=>r.tracks.filter(t=>t.net===n).reduce((s,t)=>s+Math.hypot(t.a[0]-t.b[0],t.a[1]-t.b[1]),0),bad=CHECKS.filter(k=>v[k]?.length);
	const nets=[...new Set(r.tracks.map(t=>t.net))],byLayer={};for(const t of r.tracks)(byLayer[t.net]??={})[t.layer]=(byLayer[t.net][t.layer]||0)+1;
	const viaBy={};for(const x of r.vias)viaBy[x.net]=(viaBy[x.net]||0)+1;
	const row={step:out,input:inDir,incomplete:Object.keys(v.incomplete),vias:r.vias.length,viaByNet:viaBy,lengthMm:+r.tracks.reduce((s,t)=>s+Math.hypot(t.a[0]-t.b[0],t.a[1]-t.b[1]),0).toFixed(2),usbP:+len("USB_D_P").toFixed(2),usbN:+len("USB_D_N").toFixed(2),layersByNet:byLayer,validationErrors:bad};
	console.log(JSON.stringify(row));
	r.validation.nonGroundTotal=v.nonGroundTotal;
	writeCandidate({t:{model:M},r,row:{...row,note:"GND以外を配線（多層・ビア可）。GNDは結線なし。"}},path.join(__dirname,out));
	gridImages(path.join(__dirname,out));
}
main();
