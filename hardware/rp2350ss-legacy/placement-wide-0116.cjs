// 0116: placement-0116.cjsの貪欲配置を拡張し、U1の横移動と小部品の探索範囲拡大を加えた版。正式な配置採用は行わない。
function placementTrial(base,dy,lAngle,u2dy=0,dx=0,win=5,preset={},opt={}){
	const M=JSON.parse(JSON.stringify(base)),by=Object.fromEntries(M.components.map(c=>[c.ref,c]));
	const orig=Object.fromEntries(M.components.map(c=>[c.ref,[c.x,c.y,c.a]]));
	const rot=(x,y,a)=>{const t=-a*Math.PI/180;return [x*Math.cos(t)-y*Math.sin(t),x*Math.sin(t)+y*Math.cos(t)]};
	const pt=(c,x,y)=>{const v=rot(x,y,c.a);return [c.x+v[0],c.y+v[1]]};
	const box=c=>[[c.area[0],c.area[1]],[c.area[2],c.area[1]],[c.area[2],c.area[3]],[c.area[0],c.area[3]]].map(v=>pt(c,...v));
	const dis=(a,b)=>Math.hypot(a[0]-b[0],a[1]-b[1]);
	const pad=(c,n)=>{const p=c.pads.find(p=>p.n===n);if(!p)throw Error(c.ref+"."+n);return pt(c,p.x,p.y)};
	const overlap=(a,b)=>{for(const p of [a,b])for(let i=0;i<2;i++){
		const dx=p[i+1][0]-p[i][0],dy=p[i+1][1]-p[i][1],len=Math.hypot(dx,dy);
		const proj=q=>q.map(v=>(v[0]*dy-v[1]*dx)/len);
		const x=proj(a),y=proj(b);
		if(Math.max(...x)+.05<=Math.min(...y)||Math.max(...y)+.05<=Math.min(...x))return false;
	}return true};
	const pth=M.components.filter(c=>["J2","J3"].includes(c.ref)).flatMap(c=>c.pads.map(p=>({q:pt(c,p.x,p.y),r:p.w/2+.05})));
	const pthOverlap=c=>pth.some(({q,r})=>{const [x,y]=rot(q[0]-c.x,q[1]-c.y,-c.a),b=c.area;return Math.hypot(Math.max(b[0]-x,x-b[2],0),Math.max(b[1]-y,y-b[3],0))<r-1e-8});
	const fixed=M.components.filter(c=>c.area&&(c.ref==="J1"||c.y>M.cut)),occupied=[...fixed];
	const BD=opt.portBand?require("./port-gap-0116.cjs").bands(M,opt.portBand===true?undefined:opt.portBand):null,lo=BD?BD.leftX:.25,hi=BD?BD.rightX:M.width-.25;
	const fits=c=>box(c).every(q=>q[0]>=lo&&q[0]<=hi&&q[1]>=.25&&q[1]<=M.cut-.5)&&!pthOverlap(c)&&!occupied.some(p=>overlap(box(c),box(p)));
	by.U1.y+=dy;by.U1.x+=dx;if(!fits(by.U1))return {ok:false,reason:"U1 clearance",dy,lAngle,u2dy};occupied.push(by.U1);
	const placed=new Set([...fixed.map(c=>c.ref),"J1","J2","J3","U1"]);
	// 指定部品はU1基準の相対座標で先に固定する。
	for(const [ref,[x,y,a]] of Object.entries(preset)){const c=by[ref],f=opt.presetFrame?rot(x,y,by.U1.a):[x,y];Object.assign(c,{x:by.U1.x+f[0],y:by.U1.y+f[1],a:opt.presetFrame?(a+by.U1.a)%360:a});if(!fits(c))return {ok:false,reason:"preset "+ref,dy,lAngle,u2dy};occupied.push(c);placed.add(ref)}
	const links={
		L1:[["2","U1","48"]],C4:[["1","U1","49"],["2","U1","47"]],C5:[["1","L1","1"],["1","U1","50"],["2","U1","47"]],
		X1:[["1","U1","21"]],R14:[["1","U1","22"],["2","X1","3"]],C22:[["1","X1","1"]],C23:[["1","X1","3"]],
		C18:[["1","U1","23"]],C6:[["1","U1","46"]],R5:[["2","C6","1"]],
		U5:[["1","J1","A6"],["3","J1","A7"]],D1:[["2","J1","A4B9"]],U4:[["1","D1","1"]],
		R3:[["1","U5","6"],["2","U1","52"]],R4:[["1","U5","4"],["2","U1","51"]],
		R1:[["1","J1","A5"]],R2:[["1","J1","B5"]],C1:[["1","U4","1"],["2","U4","2"]],C2:[["1","U4","5"],["2","U4","2"]],C3:[["1","U5","5"],["2","U5","2"]],
		U3:[["9","U1","32"],["10","U1","33"]],R12:[["2","U3","9"]],R13:[["2","U3","10"]],R6:[["2","U2","1"]],R7:[["1","R6","1"]]
	};
	links.U2=by.U2.pads.filter(p=>p.net.startsWith("QSPI")).map(p=>[p.n,"U1",by.U1.pads.find(q=>q.net===p.net).n]);
	const order=["L1","C4","C5","C18","X1","R14","C22","C23","C6","R5","U2","U5","D1","U4","R1","R2","C1","C2","C3","R3","R4","U3","R12","R13","R6","R7",...M.components.filter(c=>c.area&&c.y<M.cut&&!["U1","J1"].includes(c.ref)).map(c=>c.ref)];
	for(const ref of [...new Set(order)]){
		if(placed.has(ref))continue;const c=by[ref];const [ox,oy,oa]=orig[ref],ty=oy+(ref==="U2"?u2dy:oy>20?dy:0);
		const angles=ref==="L1"?[lAngle]:[...new Set([oa,0,45,90,135,180,225,270,315])];let best=null;
		const targets=(links[ref]||[]).filter(([,r])=>placed.has(r));
		for(const ang of angles)for(let y=Math.max(8.25,Math.floor((ty-win)*4)/4);y<=Math.min(M.cut-.5,ty+win);y+=.25)for(let x=.75;x<=M.width-.75;x+=.25){
			c.x=x;c.y=y;c.a=ang;
			const move=dis([x,y],[ox,ty]),cost=move*(targets.length?.45:1)+targets.reduce((sum,[n,r,p])=>sum+dis(pad(c,n),pad(by[r],p)),0)+(ang===oa?0:.02);
			if(best&&cost>=best.cost)continue;if(fits(c))best={x,y,a:ang,cost};
		}
		if(!best)return {ok:false,reason:"no site for "+ref,dy,lAngle,u2dy};
		Object.assign(c,{x:best.x,y:best.y,a:best.a});occupied.push(c);placed.add(ref);
	}
	const distances=Object.fromEntries(Object.entries(links).map(([r,ls])=>[r,ls.map(([n,s,p])=>({a:r+"."+n,b:s+"."+p,mm:Math.round(dis(pad(by[r],n),pad(by[s],p))*1000)/1000}))]));
	return {ok:true,dy,dx,lAngle,u2dy,model:M,distances};
}
module.exports={placementTrial};
