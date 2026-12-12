// 0116: 電源ネットの線を、異ネットの銅箔（線・パッド・via）との間隔を保てる範囲で太くする。
// 各線分について、中心線から異ネットの銅箔までの最短距離を求め、間隔clrを引いた2倍を上限幅とする。
"use strict";
const rot=(x,y,a)=>{const t=-a*Math.PI/180;return [x*Math.cos(t)-y*Math.sin(t),x*Math.sin(t)+y*Math.cos(t)]};

// 点と線分の距離を求める。
function pointSeg(p,a,b){const dx=b[0]-a[0],dy=b[1]-a[1],l=dx*dx+dy*dy;const u=l?Math.max(0,Math.min(1,((p[0]-a[0])*dx+(p[1]-a[1])*dy)/l)):0;return Math.hypot(p[0]-a[0]-u*dx,p[1]-a[1]-u*dy)}

// 2本の線分の距離を求める（交差していれば0）。
function segSeg(a,b,c,d){
	const cr=(o,p,q)=>(p[0]-o[0])*(q[1]-o[1])-(p[1]-o[1])*(q[0]-o[0]);
	const d1=cr(c,d,a),d2=cr(c,d,b),d3=cr(a,b,c),d4=cr(a,b,d);
	if(((d1>0&&d2<0)||(d1<0&&d2>0))&&((d3>0&&d4<0)||(d3<0&&d4>0)))return 0;
	return Math.min(pointSeg(a,c,d),pointSeg(b,c,d),pointSeg(c,a,b),pointSeg(d,a,b));
}

// 線分と軸に平行な矩形の距離を求める。
function segRect(a,b,r){
	const inR=p=>p[0]>=r[0]&&p[0]<=r[2]&&p[1]>=r[1]&&p[1]<=r[3];
	if(inR(a)||inR(b))return 0;
	const c=[[r[0],r[1]],[r[2],r[1]],[r[2],r[3]],[r[0],r[3]]];
	let m=Infinity;for(let i=0;i<4;i++)m=Math.min(m,segSeg(a,b,c[i],c[(i+1)%4]));
	return m;
}

// 部品のパッドを、ネット名付きの軸平行矩形の一覧にする。
function padRects(M){
	const out=[];
	for(const c of M.components)for(const p of c.pads){
		const v=rot(p.x,p.y,c.a),t=-c.a*Math.PI/180,hx=(Math.abs(Math.cos(t))*p.w+Math.abs(Math.sin(t))*p.h)/2,hy=(Math.abs(Math.sin(t))*p.w+Math.abs(Math.cos(t))*p.h)/2;
		const x=c.x+v[0],y=c.y+v[1];out.push({net:p.net,ref:c.ref+"."+p.n,r:[x-hx,y-hy,x+hx,y+hy],th:!!p.drill});
	}
	return out;
}

// 指定ネットの線を太くする。戻り値は変更した線の数。
function widen(T,V,M,opt){
	const nets=new Set(opt.nets),clr=opt.clr??.1,maxW=opt.maxW??.25,step=opt.step??.01,band=opt.band??[2.32,12.48];
	const P=padRects(M);
	let n=0;
	for(const t of T){
		if(!nets.has(t.net)||t.keepWidth)continue;	// keepWidthの線（検出線など電流を流さない線）は太くしない。
		let d=Infinity;
		// 異ネットの線（同じ層）。幅を広げた線同士が互いに近づくので、相手の現在の幅で測る。
		for(const s of T){if(s===t||s.net===t.net||s.layer!==t.layer)continue;d=Math.min(d,segSeg(t.a,t.b,s.a,s.b)-s.width/2)}
		// 異ネットのパッド（表面の部品のみ。PTHは両面）。
		for(const p of P){if(p.net===t.net)continue;if(t.layer!=="F.Cu"&&!p.th)continue;d=Math.min(d,segRect(t.a,t.b,p.r))}
		// 異ネットのvia（全層）。
		for(const v of V){if(v.net===t.net)continue;d=Math.min(d,Math.min(pointSeg(v.c,t.a,t.b))-v.size/2)}
		// 帯の端。
		d=Math.min(d,Math.min(t.a[0],t.b[0])-band[0],band[1]-Math.max(t.a[0],t.b[0]));
		let w=Math.floor(Math.min(maxW,2*(d-clr))/step+1e-9)*step;w=+w.toFixed(3);
		if(w>t.width+1e-9){t.width=w;n++}
	}
	return n;
}
module.exports={widen,padRects,segSeg,segRect,pointSeg};
