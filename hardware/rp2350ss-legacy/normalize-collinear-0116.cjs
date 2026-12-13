// 0116: 同一ネット・同一層の完全重複と同一直線上の部分重複を、銅箔形状を変えずに正規化する。製造不可。
// 同一直線群の全端点で区間を分割し、各区間を覆う元配線の最大幅で1本だけ出力する。
// 元の端点は全て頂点として残すため、T字接続やビア位置の接続は失われない。
const fs=require("node:fs"),path=require("node:path"),assert=require("node:assert/strict");
const {spawnSync}=require("node:child_process");
const {routeModel}=require("./route-rgb-draft.cjs");
const EPS=1e-6,len=t=>Math.hypot(t.b[0]-t.a[0],t.b[1]-t.a[1]);
function main(){
	const dir=__dirname,M=JSON.parse(fs.readFileSync(path.join(dir,"pcb-14.8-rgb-model.json"),"utf8")),R=JSON.parse(fs.readFileSync(path.join(dir,"pcb-14.8-rgb-routes.json"),"utf8"));
	const {tracks,report}=normalize(R.tracks);
	verifyCopper(R.tracks,tracks);
	const res=routeModel(M,{...R,tracks},0,null,false,{repairNets:[]});
	for(const k of ["shorts","clearanceViolations","viaSpacing","viaInPad","keepoutViolations","outside"])assert.deepEqual(res.validation[k],[],k);
	assert.equal(res.validation.minRemaining,R.validation.minRemaining);
	assert.equal(res.validation.nonGroundComplete,R.validation.nonGroundComplete);
	const canon=g=>g.map(x=>x.slice().sort().join(",")).sort();for(const [n,g] of Object.entries(R.connectionGroups))assert.deepEqual(canon(res.connectionGroups[n]),canon(g),n);
	const after=normalize(res.tracks).report;
	assert.equal(after.exactDuplicates+after.collinearOverlaps,0,"normalization not idempotent");
	// 既に正規化済みなら既存の記録を維持し、再実行で生成物が変わらないようにする。
	const norm=report.exactDuplicates+report.collinearOverlaps===0&&R.normalization?.collinearOverlaps!==undefined?R.normalization:{...report,method:"same net/layer collinear split at all endpoints; max covering width; copper union verified by sampling",geometrySetUnchanged:true,partialOverlapNotModified:false};
	const out={...res,selection:R.selection,normalization:norm};
	fs.writeFileSync(path.join(dir,"pcb-14.8-rgb-routes.json"),JSON.stringify(out)+"\n");
	const r=spawnSync(process.execPath,[path.join(dir,"export-rgb-draft.cjs")],{stdio:"inherit"});
	if(r.status!==0)throw Error("PCB export failed");
	console.log(JSON.stringify(report),R.tracks.length,"->",tracks.length);
}
function normalize(src){
	// 同一ネット・層・直線ごとに配線をまとめる。
	const groups=[],used=new Array(src.length).fill(false);let exact=0,overlaps=0;
	const seen=new Set();
	for(const t of src){const k=JSON.stringify([t.net,t.layer,t.width,[t.a,t.b].map(p=>p.map(v=>v.toFixed(6))).sort()]);if(seen.has(k))exact++;seen.add(k)}
	for(let i=0;i<src.length;i++){
		if(used[i])continue;
		const p=src[i],L=len(p);used[i]=true;
		if(L<EPS){groups.push({items:[p]});continue}
		const u=[(p.b[0]-p.a[0])/L,(p.b[1]-p.a[1])/L],cr=v=>Math.abs((v[0]-p.a[0])*u[1]-(v[1]-p.a[1])*u[0]);
		const items=[p];
		for(let j=i+1;j<src.length;j++){const q=src[j];if(used[j]||q.net!==p.net||q.layer!==p.layer||len(q)<EPS)continue;if(cr(q.a)<EPS&&cr(q.b)<EPS){items.push(q);used[j]=true}}
		groups.push({items,o:p.a,u});
	}
	const tracks=[];
	for(const g of groups){
		if(g.items.length===1){tracks.push(g.items[0]);continue}
		const pr=v=>(v[0]-g.o[0])*g.u[0]+(v[1]-g.o[1])*g.u[1];
		const iv=g.items.map(t=>{const s=pr(t.a),e=pr(t.b);return {t,s:Math.min(s,e),e:Math.max(s,e),pa:s<=e?t.a:t.b,pb:s<=e?t.b:t.a}});
		// 部分重複の有無を数える。端点接触のみは重複としない。
		let ov=false;for(let i=0;i<iv.length;i++)for(let j=i+1;j<iv.length;j++)if(Math.min(iv[i].e,iv[j].e)-Math.max(iv[i].s,iv[j].s)>EPS)ov=true;
		if(!ov){tracks.push(...g.items);continue}
		overlaps++;
		// 元座標を保持した分割点を作る。
		const pts=[];for(const x of iv)for(const [s,c] of [[x.s,x.pa],[x.e,x.pb]])if(!pts.some(q=>Math.abs(q.s-s)<EPS))pts.push({s,c});
		pts.sort((a,b)=>a.s-b.s);
		for(let k=1;k<pts.length;k++){
			const a=pts[k-1],b=pts[k],m=(a.s+b.s)/2,cover=iv.filter(x=>x.s<m&&m<x.e);
			if(!cover.length)continue;
			const best=cover.reduce((x,y)=>y.t.width>x.t.width?y:x).t;
			tracks.push({...best,a:a.c,b:b.c});
		}
	}
	return {tracks,report:{exactDuplicates:exact,collinearOverlaps:overlaps,before:src.length,after:tracks.length}};
}
function verifyCopper(a,b){
	// 両方の配線集合について、各配線の中心線と幅端を密にサンプルし、相互に被覆されることを確認する。
	const covered=(set,pt,net,layer)=>set.some(t=>{if(t.net!==net||t.layer!==layer)return false;const dx=t.b[0]-t.a[0],dy=t.b[1]-t.a[1],L2=dx*dx+dy*dy;let s=L2?((pt[0]-t.a[0])*dx+(pt[1]-t.a[1])*dy)/L2:0;s=Math.max(0,Math.min(1,s));return Math.hypot(pt[0]-t.a[0]-s*dx,pt[1]-t.a[1]-s*dy)<=t.width/2+1e-7});
	for(const [x,y] of [[a,b],[b,a]])for(const t of x){
		const L=len(t),n=Math.max(2,Math.ceil(L/0.01)),nx=L?-(t.b[1]-t.a[1])/L:0,ny=L?(t.b[0]-t.a[0])/L:1;
		for(let i=0;i<=n;i++)for(const o of [-0.999,-0.5,0,0.5,0.999]){const pt=[t.a[0]+(t.b[0]-t.a[0])*i/n+nx*o*t.width/2,t.a[1]+(t.b[1]-t.a[1])*i/n+ny*o*t.width/2];assert.ok(covered(y,pt,t.net,t.layer),"copper changed "+t.net)}
	}
}
main();
