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
	// 軍用地図風のセル記号。X: x=-5.08〜-2.54をA、+x方向へB,C…。Y: y=7.62〜10.16をA、+y方向へB,C…（y<7.62は記号なし）。
	for(let k=-2;k<2;k++){s+=`<text x="${(CX+(k+.5)*P).toFixed(3)}" y="${(2.5*P+.2).toFixed(3)}" font-size=".6" font-weight="bold" text-anchor="middle" fill="#ffd166" stroke="none">${String.fromCharCode(65+k+2)}</text>`}
	for(let k=3;k*P<L;k++){s+=`<text x="${(W+.25).toFixed(3)}" y="${((k+.5)*P+.2).toFixed(3)}" font-size=".6" font-weight="bold" text-anchor="start" fill="#ffd166" stroke="none">${k-3+4<26?String.fromCharCode(69+k-3):"?"}</text>`}
	return s+"</g>";
}
// 重要度別の配線色。赤=差動・高速信号（短く）、橙=マイコンのパスコン等（比較的短く）。
const RED=/^(USB_D_[PN]|USB_D[PM]|QSPI_S(CLK|D[0-3])|XIN|XOUT|XTAL_OUT|VREG_LX)$/,ORANGE=/^(1V1|VREG_AVDD)$/;
function critClass(net){if(RED.test(net))return "#e60000";if(ORANGE.test(net))return "#ff8c00";return null}
// 各パネルの層名（ファイル名から決める）。
function panelLayers(name){
	if(/-layers/.test(name))return ["assembly","F.Cu","In1.Cu","In2.Cu","B.Cu"];
	if(/-front/.test(name))return ["assembly"];
	const m=name.match(/-layer-([a-d])/);return m?[["F.Cu","In1.Cu","In2.Cu","B.Cu"]["abcd".indexOf(m[1])]]:[];
}
// KiCad風に、配線上へネット名を小さく（縁取りなし）書く。文字が収まる長さの線分は全て対象にする（ラベル同士は近接を避ける）。
function netLabels(R,lay){
	const FS=.2,CW=.6*FS,by={};
	for(const t of R.tracks){if(t.layer!==lay)continue;const l=Math.hypot(t.b[0]-t.a[0],t.b[1]-t.a[1]);if(l>.2)(by[t.net]??=[]).push({t,l})}
	let s='<g class="netlabel" font-family="sans-serif" font-size="'+FS+'" text-anchor="middle" fill="#ffffff" stroke="none">';
	for(const [n,arr] of Object.entries(by)){
		arr.sort((a,b)=>b.l-a.l);const need=n.length*CW+.08,used=[];let cnt=0;
		for(const {t,l} of arr){
			if(l<need&&cnt>0)break;
			const mx=(t.a[0]+t.b[0])/2,my=(t.a[1]+t.b[1])/2;
			if(used.some(u=>Math.hypot(u[0]-mx,u[1]-my)<need))continue;
			let ang=Math.atan2(t.b[1]-t.a[1],t.b[0]-t.a[0])*180/Math.PI;if(ang>90)ang-=180;if(ang<=-90)ang+=180;
			s+=`<text transform="translate(${mx.toFixed(3)} ${my.toFixed(3)}) rotate(${ang.toFixed(1)})" y="${(FS*.35).toFixed(3)}">${n}</text>`;used.push([mx,my]);cnt++;
		}
	}
	return s+"</g>";
}
// パッド名（部品.パッド番号とネット名の2行）をパッド上に小さく書く。表層とassemblyのみ。縦長パッドは縦書き（回転）にする。
function padLabels(M){
	const FS=.16;let s='<g class="padlabel" font-family="sans-serif" font-size="'+FS+'" text-anchor="middle" fill="#10201c" stroke="none">';
	for(const c of M.components){
		const a=-c.a*Math.PI/180;
		for(const p of c.pads){
			const x=c.x+p.x*Math.cos(a)-p.y*Math.sin(a),y=c.y+p.x*Math.sin(a)+p.y*Math.cos(a);
			// 回転後の見かけの寸法で縦横を判定する。
			const q=((c.a%180)+180)%180===90,w=q?p.h:p.w,h=q?p.w:p.h,rot=h>w*1.3?-90:0;
			if(c.ref==="J2"||c.ref==="J3")continue;	// ピンヘッダはhdrLabelsで大きく書く。
			s+=`<text transform="translate(${x.toFixed(3)} ${y.toFixed(3)}) rotate(${rot})"><tspan x="0" dy="${(-FS*.1).toFixed(3)}">${c.ref}.${p.n}</tspan><tspan x="0" dy="${(FS*1.05).toFixed(3)}">${p.net}</tspan></text>`;
		}
	}
	return s+"</g>";
}
// ピンヘッダJ2/J3の端子番号と役割（ネット名）を穴の上に大きく書く。全層に出す。
function hdrLabels(M){
	let s='<g class="hdrlabel" font-family="sans-serif" text-anchor="middle" fill="#ffffff" stroke="#10201c" stroke-width=".04" paint-order="stroke">';
	for(const c of M.components.filter(c=>c.ref==="J2"||c.ref==="J3"))for(const p of c.pads){const x=c.x+p.x,y=c.y+p.y,n=p.net==="NC"?"—":p.net;
		s+=`<text x="${x.toFixed(3)}" y="${(y-.12).toFixed(3)}" font-size=".26">${c.ref}.${p.n}</text><text x="${x.toFixed(3)}" y="${(y+.26).toFixed(3)}" font-size="${n.length>4?.27:.34}" font-weight="bold">${n}</text>`}
	return s+"</g>";
}
// 配置済み部品の外形（コートヤード）と参照名。F.Cuパネル用（assemblyは本体を既に描いている）。
function partOutlines(M){
	const {courtyard}=require("./port-gap-0116.cjs");let s='<g class="parts" fill="none" font-family="sans-serif" text-anchor="middle">';
	for(const c of M.components.filter(c=>c.area)){const b=courtyard(c);s+=`<rect x="${b[0].toFixed(3)}" y="${b[1].toFixed(3)}" width="${(b[2]-b[0]).toFixed(3)}" height="${(b[3]-b[1]).toFixed(3)}" stroke="#9fd8ff" stroke-width=".05" stroke-dasharray=".25 .12"/><text x="${((b[0]+b[2])/2).toFixed(3)}" y="${(b[1]-.12).toFixed(3)}" font-size=".42" fill="#9fd8ff" stroke="none">${c.ref}</text>`}
	return s+"</g>";
}
function critGroup(R,layer,legend,M){
	const lay=layer==="assembly"?"F.Cu":layer;let s='<g class="crit" fill="none" stroke-linecap="round">';
	for(const t of R.tracks){const c=critClass(t.net);if(!c||t.layer!==lay)continue;s+=`<path d="M${t.a[0]} ${t.a[1]}L${t.b[0]} ${t.b[1]}" stroke="${c}" stroke-width="${t.width}" stroke-opacity=".95"/>`}
	s+="</g>"+netLabels(R,lay)+(lay==="F.Cu"&&M?(layer==="assembly"?"":partOutlines(M))+padLabels(M):"")+(M?hdrLabels(M):"");
	if(legend)s+=`<g font-family="sans-serif" font-size=".5"><rect x="0" y="62.9" width=".9" height=".35" fill="#e60000"/><text x="1.1" y="63.2">差動・高速</text><rect x="5.2" y="62.9" width=".9" height=".35" fill="#ff8c00"/><text x="6.3" y="63.2">パスコン等</text></g>`;
	return s;
}
function addGrid(svg,R,name,MD){
	// 各レイヤー枠（translate(x 5.1)）ごとに同じグリッドを重ねる。
	const xs=[...svg.matchAll(/<g transform="translate\(([0-9.]+) 5\.1\)">/g)].map(m=>m[1]);
	if(!xs.length)throw Error("no panels");
	const pl=R?panelLayers(name):[];
	const add=xs.map((x,i)=>`<g transform="translate(${x} 5.1)">${gridGroup()}${R&&pl[i]?critGroup(R,pl[i],i===0,MD):""}</g>`).join("");
	return svg.replace(/<\/svg>\s*$/,add+"</svg>\n");
}
// 指定ディレクトリのRP2350ss-14.8-rgb*.svgにグリッドを描いた *-grid.svg/.png を作る。PNGは2.8倍（全層7661 px幅で、8000 px以下）。
function gridImages(dir){
	const names=fs.readdirSync(dir).filter(n=>/^RP2350ss-14\.8-rgb.*\.svg$/.test(n)&&!n.endsWith("-grid.svg")),out=[];
	const rp=path.join(dir,"pcb-14.8-rgb-routes.json"),R=fs.existsSync(rp)?JSON.parse(fs.readFileSync(rp,"utf8")):null,mp=path.join(dir,"pcb-14.8-rgb-model.json"),MD=fs.existsSync(mp)?JSON.parse(fs.readFileSync(mp,"utf8")):null;
	for(const n of names){const g=n.replace(".svg","-grid.svg");fs.writeFileSync(path.join(dir,g),addGrid(fs.readFileSync(path.join(dir,n),"utf8"),R,n,MD));out.push(g)}
	const script=`const fs=require("fs"),path=require("path");let pw;try{pw=require("playwright")}catch(e){pw=require("/opt/node22/lib/node_modules/playwright")}
(async()=>{const b=await pw.chromium.launch(),pg=await b.newPage({deviceScaleFactor:2.8});for(const n of JSON.parse(process.argv[2])){await pg.setContent('<body style="margin:0;background:#fff">'+fs.readFileSync(path.join(process.argv[1],n),"utf8")+'</body>');const e=await pg.$("svg");await e.screenshot({path:path.join(process.argv[1],n.replace(".svg",".png"))})}await b.close()})()`;
	const r=require("node:child_process").spawnSync(process.execPath,["-e",script,dir,JSON.stringify(out)],{stdio:"inherit"});
	if(r.status!==0)throw Error("grid PNG failed");
	return out;
}
module.exports={addGrid,gridImages};
if(require.main===module)console.log(gridImages(path.resolve(process.argv[2])).join(" "));
