// SVGの各レイヤー枠に2.54 mmグリッドを独立して描き、PNGへ変換する（画像提示用）。
// x=0は基板中心、y=0はJ1の上端（モデル座標y=0、J1本体の上端）。
const fs=require("node:fs"),path=require("node:path");
const W=14.8,L=62.5,P=2.54,CX=W/2;
function gridGroup(){
	let s='<g class="grid25" fill="none" stroke-linecap="butt" font-family="sans-serif">';
	// 縦線（x）: 基板中心を0として2.54 mmごと。
	for(let k=Math.ceil(-CX/P);k*P<=CX+1e-9;k++){
		const x=CX+k*P,axis=k===0;
		s+=`<line x1="${x.toFixed(3)}" y1="0" x2="${x.toFixed(3)}" y2="${L}" stroke="${axis?"#ff2bd6":"#ffffff"}" stroke-opacity="${axis?.9:.42}" stroke-width="${axis?.07:.035}"/>`;
		s+=`<text x="${x.toFixed(3)}" y="-.22" font-size=".42" text-anchor="middle" fill="${axis?"#ff2bd6":"#506870"}" stroke="none">${(k*P).toFixed(2).replace(/\.?0+$/,"")||"0"}</text>`;
	}
	// 横線（y）: J1上端を0として2.54 mmごと。
	for(let k=0;k*P<=L+1e-9;k++){
		const y=k*P,axis=k===0;
		s+=`<line x1="0" y1="${y.toFixed(3)}" x2="${W}" y2="${y.toFixed(3)}" stroke="${axis?"#ff2bd6":"#ffffff"}" stroke-opacity="${axis?.9:.42}" stroke-width="${axis?.07:.035}"/>`;
		s+=`<text x="-.2" y="${(y+.15).toFixed(3)}" font-size=".42" text-anchor="end" fill="${axis?"#ff2bd6":"#506870"}" stroke="none">${y.toFixed(2).replace(/\.?0+$/,"")||"0"}</text>`;
	}
	return s+"</g>";
}
function addGrid(svg){
	// 各レイヤー枠（translate(x 5.1)）ごとに同じグリッドを重ねる。
	const xs=[...svg.matchAll(/<g transform="translate\(([0-9.]+) 5\.1\)">/g)].map(m=>m[1]);
	if(!xs.length)throw Error("no panels");
	const add=xs.map(x=>`<g transform="translate(${x} 5.1)">${gridGroup()}</g>`).join("");
	return svg.replace(/<\/svg>\s*$/,add+"</svg>\n");
}
// 指定ディレクトリのRP2350ss-14.8-rgb*.svgにグリッドを描いた *-grid.svg/.png を作る。PNGは2.8倍（全層7661 px幅で、8000 px以下）。
function gridImages(dir){
	const names=fs.readdirSync(dir).filter(n=>/^RP2350ss-14\.8-rgb.*\.svg$/.test(n)&&!n.endsWith("-grid.svg")),out=[];
	for(const n of names){const g=n.replace(".svg","-grid.svg");fs.writeFileSync(path.join(dir,g),addGrid(fs.readFileSync(path.join(dir,n),"utf8")));out.push(g)}
	const script=`const fs=require("fs"),path=require("path");let pw;try{pw=require("playwright")}catch(e){pw=require("/opt/node22/lib/node_modules/playwright")}
(async()=>{const b=await pw.chromium.launch(),pg=await b.newPage({deviceScaleFactor:2.8});for(const n of JSON.parse(process.argv[2])){await pg.setContent('<body style="margin:0;background:#fff">'+fs.readFileSync(path.join(process.argv[1],n),"utf8")+'</body>');const e=await pg.$("svg");await e.screenshot({path:path.join(process.argv[1],n.replace(".svg",".png"))})}await b.close()})()`;
	const r=require("node:child_process").spawnSync(process.execPath,["-e",script,dir,JSON.stringify(out)],{stdio:"inherit"});
	if(r.status!==0)throw Error("grid PNG failed");
	return out;
}
module.exports={addGrid,gridImages};
if(require.main===module)console.log(gridImages(path.resolve(process.argv[2])).join(" "));
