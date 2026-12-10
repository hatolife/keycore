// 0116: J2/J3の各ポート（ピンヘッダ穴）の隙間・外側帯の定義と違反検査。部品・配線・ビアをこの帯へ入れない規則を配置・ルータ・検査で共有する。
const PADDING=.1; // 配線・ビア禁止の隙間矩形の、ポートランド外縁からの余白。
const HALF_PITCH=1.27; // 部品禁止帯の幅。ピン中心から2.54 mmピッチのヘッダ本体外縁まで。
function ports(M){
	// J2/J3のランドを世界座標へ変換する。どちらも0度配置を前提とする。
	return ["J2","J3"].map(ref=>{
		const c=M.components.find(c=>c.ref===ref);if(!c||c.a%360!==0)throw Error("port connector "+ref);
		const pads=c.pads.map(p=>({x:c.x+p.x,y:c.y+p.y,r:Math.max(p.w,p.h)/2})).sort((a,b)=>a.y-b.y);
		return {ref,left:c.x<M.width/2,pads};
	});
}
function bands(M,half=HALF_PITCH){
	// 部品を入れてはならない帯のX範囲とY範囲を返す。
	const ps=ports(M),L=ps.find(p=>p.left),R=ps.find(p=>!p.left);
	return {leftX:Math.max(...L.pads.map(p=>p.x))+half,rightX:Math.min(...R.pads.map(p=>p.x))-half,y0:Math.min(...ps.flatMap(p=>p.pads.map(q=>q.y-q.r))),y1:Math.max(...ps.flatMap(p=>p.pads.map(q=>q.y+q.r)))};
}
function gapRects(M){
	// 隣り合うランドの間の矩形（配線・ビア禁止）を返す。
	const out=[];
	for(const p of ports(M))for(let i=1;i<p.pads.length;i++){
		const a=p.pads[i-1],b=p.pads[i],y0=a.y+a.r,y1=b.y-b.r;if(y1-y0<.05)continue;
		out.push({ref:p.ref,box:p.left?[0,y0,a.x+a.r+PADDING,y1]:[a.x-a.r-PADDING,y0,M.width,y1]});
	}
	return out;
}
function segRectDist(a,b,r){
	// 線分と矩形の距離（交差時は0）。
	const inside=p=>p[0]>=r[0]&&p[0]<=r[2]&&p[1]>=r[1]&&p[1]<=r[3];if(inside(a)||inside(b))return 0;
	const corners=[[r[0],r[1]],[r[2],r[1]],[r[2],r[3]],[r[0],r[3]]],ps=(p,s,t)=>{const dx=t[0]-s[0],dy=t[1]-s[1],L=dx*dx+dy*dy;let u=L?((p[0]-s[0])*dx+(p[1]-s[1])*dy)/L:0;u=Math.max(0,Math.min(1,u));return Math.hypot(p[0]-s[0]-u*dx,p[1]-s[1]-u*dy)};
	const cross=(p,q,s,t)=>{const d=(x,y,z)=>(y[0]-x[0])*(z[1]-x[1])-(y[1]-x[1])*(z[0]-x[0]);return d(p,q,s)*d(p,q,t)<0&&d(s,t,p)*d(s,t,q)<0};
	let m=Infinity;for(let i=0;i<4;i++){const s=corners[i],t=corners[(i+1)%4];if(cross(a,b,s,t))return 0;m=Math.min(m,ps(a,s,t),ps(b,s,t),ps(s,a,b))}
	return m;
}
function courtyard(c){
	// 回転後の暫定実装領域の外接矩形。
	const t=-c.a*Math.PI/180,pts=[[c.area[0],c.area[1]],[c.area[2],c.area[1]],[c.area[2],c.area[3]],[c.area[0],c.area[3]]].map(([x,y])=>[c.x+x*Math.cos(t)-y*Math.sin(t),c.y+x*Math.sin(t)+y*Math.cos(t)]);
	return [Math.min(...pts.map(p=>p[0])),Math.min(...pts.map(p=>p[1])),Math.max(...pts.map(p=>p[0])),Math.max(...pts.map(p=>p[1]))];
}
function portGapViolations(M,R,half=HALF_PITCH){
	// 配置済み部品・配線・ビアのポート帯/隙間への侵入を列挙する（0.01 mm未満の接触も違反）。
	const bd=bands(M,half),gaps=gapRects(M),out={components:[],tracks:[],vias:[]};
	for(const c of M.components){
		if(!c.area||["J1","J2","J3"].includes(c.ref)||c.y>M.cut)continue;
		const b=courtyard(c);if((b[0]<bd.leftX||b[2]>bd.rightX)&&b[3]>bd.y0&&b[1]<bd.y1)out.components.push(c.ref);
	}
	for(const [i,t] of (R?.tracks||[]).entries())for(const g of gaps)if(segRectDist(t.a,t.b,g.box)<t.width/2-1e-9){out.tracks.push({index:i,net:t.net,port:g.ref});break}
	for(const [i,v] of (R?.vias||[]).entries())for(const g of gaps)if(segRectDist(v.c,v.c,g.box)<v.size/2-1e-9){out.vias.push({index:i,net:v.net,port:g.ref});break}
	return out;
}
module.exports={PADDING,HALF_PITCH,bands,gapRects,portGapViolations,courtyard};
