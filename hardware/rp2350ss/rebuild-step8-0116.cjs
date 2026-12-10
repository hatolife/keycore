// 0116: 白紙再作成step8。step7（J1直結部品とU2、配線済み）に、残りの部品（J2/J3を除く）を元の配置（0116-097）で置く。配線は追加しない。
// 元の位置がx範囲違反・部品干渉・既存配線との干渉を起こす場合は、最も近い合法位置へ補正する。製造不可。
const fs=require("node:fs"),path=require("node:path");
const {writeCandidate}=require("./u1-port-clear-0116.cjs"),{gridImages}=require("./grid-overlay-0116.cjs"),{courtyard}=require("./port-gap-0116.cjs");
const XC=7.4,XL=XC-5.08,XR=XC+5.08,SKIP=new Set(["J2","J3"]),CLR=.1;
const rot=(x,y,a)=>{const t=-a*Math.PI/180;return [x*Math.cos(t)-y*Math.sin(t),x*Math.sin(t)+y*Math.cos(t)]};
const hit=(u,v,m=.05)=>Math.min(u[2],v[2])-Math.max(u[0],v[0])>m&&Math.min(u[3],v[3])-Math.max(u[1],v[1])>m;
// パッドの外接箱（世界座標）。
function padBoxes(c){return c.pads.map(p=>{const [dx,dy]=rot(p.x,p.y,c.a),q=((c.a%180)+180)%180===90,w=q?p.h:p.w,h=q?p.w:p.h;return [c.x+dx-w/2,c.y+dy-h/2,c.x+dx+w/2,c.y+dy+h/2]})}
// 既存配線（太さを含む箱）と部品のパッドが近すぎないか。
function hitsTrack(c,tracks){const pb=padBoxes(c);for(const t of tracks){const w=t.width/2+CLR,b=[Math.min(t.a[0],t.b[0])-w,Math.min(t.a[1],t.b[1])-w,Math.max(t.a[0],t.b[0])+w,Math.max(t.a[1],t.b[1])+w];for(const p of pb)if(hit(p,b,0))return true}return false}
function legal(c,others,tracks){const b=courtyard(c);if(b[0]<XL-1e-9||b[2]>XR+1e-9||b[1]<.25||b[3]>62.25)return false;for(const o of others)if(hit(b,courtyard(o)))return false;return !hitsTrack(c,tracks)}
function place(c,others,tracks){
	const x0=c.x,y0=c.y;if(legal(c,others,tracks))return 0;
	let best=null;
	for(let d=1;d<=240&&!best;d++){const r=d*.25;let cand=[];
		for(let i=-d;i<=d;i++)for(let j=-d;j<=d;j++){if(Math.max(Math.abs(i),Math.abs(j))!==d)continue;cand.push([x0+i*.25,y0+j*.25])}
		cand.sort((a,b)=>Math.hypot(a[0]-x0,a[1]-y0)-Math.hypot(b[0]-x0,b[1]-y0));
		for(const [x,y] of cand){c.x=x;c.y=y;if(legal(c,others,tracks)){best=[x,y];break}}}
	if(!best){c.x=x0;c.y=y0;throw Error("no legal position "+c.ref)}
	return Math.hypot(c.x-x0,c.y-y0);
}
function main(){
	const out="0116-108-rebuild-step8-all-parts",d7=path.join(__dirname,"0116-107-rebuild-step7-min-width");
	const M=JSON.parse(fs.readFileSync(path.join(d7,"pcb-14.8-rgb-model.json"),"utf8")),R=JSON.parse(fs.readFileSync(path.join(d7,"pcb-14.8-rgb-routes.json"),"utf8"));
	const src=JSON.parse(fs.readFileSync(path.join(__dirname,"0116-097-l1-channel-wide-candidate","pcb-14.8-rgb-model.json"),"utf8")),have=new Set(M.components.map(c=>c.ref));
	const add=src.components.filter(c=>!have.has(c.ref)&&!SKIP.has(c.ref)).map(c=>JSON.parse(JSON.stringify(c))).sort((a,b)=>a.y-b.y||a.x-b.x),moved=[];
	// 大きい部品を先に確定させる（外接面積の降順）。ただし元位置のy昇順を安定のため併用する。
	const area=c=>{const b=courtyard(c);return (b[2]-b[0])*(b[3]-b[1])};add.sort((a,b)=>area(b)-area(a));
	const placed=[...M.components];
	for(const c of add){const d=place(c,placed,R.tracks);if(d>0)moved.push([c.ref,+d.toFixed(2)]);placed.push(c)}
	M.components=placed;
	const stub={tracks:R.tracks,vias:R.vias,keepouts:[],topKeepouts:[],validation:{nonGroundComplete:0,nonGroundTotal:0,incomplete:{}}};
	writeCandidate({t:{model:M},r:stub,row:{step:out,note:"step7の配線のまま、残りの部品（J2/J3除く）を元の配置で置いた。新規配線なし。",movedFromOriginal:moved}},path.join(__dirname,out));
	gridImages(path.join(__dirname,out));
	console.log("added",add.length,"moved",JSON.stringify(moved));
	console.log(placed.map(c=>[c.ref,c.x,c.y,c.a].join(" ")).join("; "));
}
main();
