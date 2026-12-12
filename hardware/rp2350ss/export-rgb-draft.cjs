// Node.js: generate the KiCad PCB and review SVGs from the same model and route result.
// 生成物は設計途中の図面であり、製造不可。
function exportModel(M,R){
	const W=M.width,L=M.length,CUT=M.cut,fmt=n=>String(Math.round(n*1e6)/1e6),q=s=>JSON.stringify(String(s)),xy=(x,y)=>fmt(x)+" "+fmt(y),at=(x,y)=>xy(x+50,y+50);
	const esc=s=>String(s).replace(/&/g,"&amp;").replace(/</g,"&lt;").replace(/>/g,"&gt;").replace(/"/g,"&quot;");
	const names=[...new Set(M.components.flatMap(c=>c.pads.map(p=>p.net)).filter(n=>n!=="NC"))],id=Object.fromEntries(names.map((n,i)=>[n,i+1]));
	const pcbLayers=["F.Cu","In1.Cu","In2.Cu","B.Cu"];
	let uid=0;function stamp(){return `(tstamp 40b8216a-2026-4a09-8000-${(++uid).toString(16).padStart(12,"0")})`}
	let board=`(kicad_pcb (version 20221018) (generator pcbnew)
 (general (thickness 1.6)) (paper "A4")
 (title_block (title "RP2350ss - 14.8mm RGB partial routing - NOT FOR FABRICATION") (rev "DRAFT"))
 (layers (0 "F.Cu" signal) (1 "In1.Cu" power) (2 "In2.Cu" signal) (31 "B.Cu" signal) (35 "F.Paste" user) (36 "B.SilkS" user) (37 "F.SilkS" user) (38 "B.Mask" user) (39 "F.Mask" user) (40 "Dwgs.User" user "User.Drawings") (41 "Cmts.User" user "User.Comments") (44 "Edge.Cuts" user) (46 "B.CrtYd" user "B.Courtyard") (47 "F.CrtYd" user "F.Courtyard") (48 "B.Fab" user) (49 "F.Fab" user))
 (setup (pad_to_mask_clearance 0))
 (net 0 "")
${names.map(n=>` (net ${id[n]} ${q(n)})`).join("\n")}
`;
	for(const c of M.components){
		const exclude=c.dnp||c.ref.startsWith("TP")||["J2","J3"].includes(c.ref),pth=["J2","J3"].includes(c.ref);
		board+=` (footprint ${q("RP2350ss:DRAFT_"+c.ref)} (layer "F.Cu") (at ${at(c.x,c.y)} ${c.a}) ${stamp()} (descr "Reconstructed draft footprint - verify actual land pattern")
  (attr ${pth?"through_hole":"smd"}${exclude?" exclude_from_pos_files exclude_from_bom":""})
  (fp_text reference ${q(c.ref)} (at 0 0 ${c.a}) (layer "F.SilkS") hide (effects (font (size 0.65 0.65) (thickness 0.10))) ${stamp()})
  (fp_text value ${q(c.value)} (at 0 0 ${c.a}) (layer "F.Fab") hide (effects (font (size 0.65 0.65) (thickness 0.10))) ${stamp()})\n`;
		for(const [g,layer,w] of [[c.body,"F.Fab",.1],[c.area,"F.CrtYd",.05]])if(g)board+=`  (fp_rect (start ${xy(g[0],g[1])}) (end ${xy(g[2],g[3])}) (stroke (width ${w}) (type solid)) (fill none) (layer "${layer}") ${stamp()})\n`;
		if(c.marking&&c.ref==="L1")board+=`  (fp_circle (center -0.68 -0.35) (end -0.56 -0.35) (stroke (width 0.05) (type solid)) (fill solid) (layer "F.Fab") ${stamp()})\n`;
		if(pth)for(const p of c.pads)board+=`  (fp_circle (center ${xy(p.x,p.y)}) (end ${xy(p.x+1,p.y)}) (stroke (width 0.05) (type solid)) (fill none) (layer "F.CrtYd") ${stamp()})\n`;
		for(const p of c.pads){
			const ep=({U1:"61",U2:"9",U3:"21"})[c.ref]===p.n,maskOnly=ep||c.ref.startsWith("TP")||["JP1","J4"].includes(c.ref),layers=p.drill?'"*.Cu" "*.Mask"':maskOnly?'"F.Cu" "F.Mask"':'"F.Cu" "F.Paste" "F.Mask"';
			const dr=p.drill?`(drill ${p.drill[0]===p.drill[1]?fmt(p.drill[0]):"oval "+xy(...p.drill)}) `:"";
			board+=`  (pad ${q(p.n)} ${p.type} ${p.shape} (at ${xy(p.x,p.y)} ${c.a}) (size ${xy(p.w,p.h)}) ${dr}(layers ${layers}) ${id[p.net]?`(net ${id[p.net]} ${q(p.net)}) `:""}${stamp()})\n`;
			if(ep)for(const i of [-1,1])for(const j of [-1,1])board+=`  (pad "" smd rect (at ${xy(p.x+i*p.w/4,p.y+j*p.h/4)} ${c.a}) (size ${xy(p.w*.39,p.h*.39)}) (layers "F.Paste") ${stamp()})\n`;
		}
		board+=" )\n";
	}
	board+=` (gr_rect (start ${at(0,0)}) (end ${at(W,L)}) (stroke (width 0.05) (type solid)) (fill none) (layer "Edge.Cuts") ${stamp()})
 (gr_line (start ${at(0,CUT)}) (end ${at(W,CUT)}) (stroke (width 0.15) (type dash)) (layer "Dwgs.User") ${stamp()})
 (gr_text "RP2350ss RGB - DRAFT" (at ${at(W/2,61)}) (layer "Dwgs.User") (effects (font (size 0.7 0.7) (thickness 0.12))) ${stamp()})
`;
	for(const t of R.tracks)board+=` (segment (start ${at(...t.a)}) (end ${at(...t.b)}) (width ${t.width}) (layer ${q(t.layer)}) (net ${id[t.net]}) ${stamp()})\n`;
	for(const v of R.vias)board+=` (via (at ${at(...v.c)}) (size ${v.size}) (drill ${v.drill}) (layers "F.Cu" "B.Cu") (net ${id[v.net]}) ${stamp()})\n`;
	for(const [y0,y1] of [[.3,CUT-.35],[CUT+.35,L-.3]])board+=` (zone (net ${id.GND}) (net_name "GND") (layer "In1.Cu") ${stamp()} (hatch edge 0.5) (connect_pads (clearance 0.15)) (min_thickness 0.15) (filled_areas_thickness no) (fill yes (thermal_gap 0.20) (thermal_bridge_width 0.25)) (polygon (pts ${[[.3,y0],[W-.3,y0],[W-.3,y1],[.3,y1]].map(p=>`(xy ${at(...p)})`).join(" ")})))\n`;
	// 内層のL1/LX禁止領域をRule Areaにする。
	for(const k of (R.keepouts||[]))for(const l of ["In1.Cu","In2.Cu","B.Cu"])board+=` (zone (net 0) (net_name "") (layer ${q(l)}) ${stamp()} (hatch edge 0.5) (keepout (tracks not_allowed) (vias not_allowed) (pads not_allowed) (copperpour not_allowed) (footprints allowed)) (polygon (pts ${k.polygon.map(p=>`(xy ${at(...p)})`).join(" ")})))\n`;
	for(const k of (R.topKeepouts||[]))board+=` (zone (net 0) (net_name "") (layer "F.Cu") ${stamp()} (hatch edge 0.5) (keepout (tracks allowed) (vias not_allowed) (pads allowed) (copperpour not_allowed) (footprints allowed)) (polygon (pts ${k.polygon.map(p=>`(xy ${at(...p)})`).join(" ")})))\n`;
	board+=")\n";
	const colors={"F.Cu":"#dfad56","In1.Cu":"#4cba9c","In2.Cu":"#63b0f2","B.Cu":"#e68a9e"};
	const tr=(x,y,a)=>{let t=-a*Math.PI/180;return [x*Math.cos(t)-y*Math.sin(t),x*Math.sin(t)+y*Math.cos(t)]};
	const layerTitle={"F.Cu":"a / F.Cu","In1.Cu":"b / In1.Cu","In2.Cu":"c / In2.Cu","B.Cu":"d / B.Cu","assembly":"Top assembly"};
	function plot(layer){
		const assembly=layer==="assembly",cu=assembly?"F.Cu":layer;
		let s=`<rect width="${W}" height="${L}" rx=".12" fill="#183d37" stroke="#122d2b" stroke-width=".08"/>`;
		if(cu==="In1.Cu"){
			for(const [y0,y1] of [[.3,CUT-.35],[CUT+.35,L-.3]])s+=`<rect x=".3" y="${y0}" width="${W-.6}" height="${fmt(y1-y0)}" fill="url(#zoneHatch)" stroke="#58c1a2" stroke-width=".08" stroke-dasharray=".3 .15"/>`;
		}
		for(const k of (cu==="F.Cu"?(R.topKeepouts||[]):(R.keepouts||[]))){
			s+=`<polygon points="${k.polygon.map(p=>p.map(fmt).join(",")).join(" ")}" fill="${cu==="F.Cu"?"none":"#183d37"}" stroke="#f17b62" stroke-width=".08" stroke-dasharray=".22 .13"><title>${esc(k.tag)} keepout</title></polygon>`;
		}
		for(const t of R.tracks.filter(t=>t.layer===cu))s+=`<path d="M${xy(...t.a)} L${xy(...t.b)}" fill="none" stroke="${colors[cu]}" stroke-width="${t.width}" stroke-linecap="round"><title>${esc(t.net)}</title></path>`;
		for(const c of M.components){
			s+=`<g transform="translate(${c.x} ${c.y}) rotate(${-c.a})">`;
			for(const p of c.pads){
				if(!p.drill&&cu!=="F.Cu")continue;
				const fill=p.type==="np_thru_hole"?"#183d37":p.net==="NC"?"#9ea8a5":"#d2b46f";
				if(cu==="In1.Cu"&&p.drill&&p.net!=="GND"){const w=p.w+.3,h=p.h+.3;s+=`<rect x="${fmt(p.x-w/2)}" y="${fmt(p.y-h/2)}" width="${fmt(w)}" height="${fmt(h)}" rx="${fmt(Math.min(w,h)/2)}" fill="#183d37"/>`}
				if(p.shape==="circle")s+=`<circle cx="${p.x}" cy="${p.y}" r="${fmt(p.w/2)}" fill="${fill}" stroke="#e7d098" stroke-width=".025"><title>${esc(c.ref+"."+p.n+" "+p.net)}</title></circle>`;
				else s+=`<rect x="${fmt(p.x-p.w/2)}" y="${fmt(p.y-p.h/2)}" width="${p.w}" height="${p.h}" rx="${p.shape==="oval"?Math.min(p.w,p.h)/2:0}" fill="${fill}" stroke="#e7d098" stroke-width=".025"><title>${esc(c.ref+"."+p.n+" "+p.net)}</title></rect>`;
				if(p.drill){const [w,h]=p.drill;s+=`<rect x="${fmt(p.x-w/2)}" y="${fmt(p.y-h/2)}" width="${w}" height="${h}" rx="${Math.min(w,h)/2}" fill="#122725"/>`}
			}
			s+="</g>";
		}
		for(const v of R.vias){
			if(cu==="In1.Cu"&&v.net!=="GND")s+=`<circle cx="${v.c[0]}" cy="${v.c[1]}" r="${v.size/2+.15}" fill="#183d37"/>`;
			s+=`<circle cx="${v.c[0]}" cy="${v.c[1]}" r="${v.size/2}" fill="#c9ab69" stroke="#ebcf8d" stroke-width=".025"><title>${esc(v.net+" "+v.kind)}</title></circle><circle cx="${v.c[0]}" cy="${v.c[1]}" r="${v.drill/2}" fill="#132b28"/>`;
		}
		if(assembly)for(const c of M.components){
			if(c.body){const [x0,y0,x1,y1]=c.body,fill=c.ref==="J1"||c.ref==="X1"||c.ref.startsWith("SW")?"#aeb6b9":c.ref==="D2"?"#dfdbd2":c.ref.startsWith("C")?"#c4ad8b":"#273335";s+=`<g transform="translate(${c.x} ${c.y}) rotate(${-c.a})"><rect x="${x0}" y="${y0}" width="${fmt(x1-x0)}" height="${fmt(y1-y0)}" rx=".07" fill="${c.dnp?"none":fill}" fill-opacity=".82" stroke="#a4b7ac" stroke-width=".05"${c.dnp?' stroke-dasharray=".2 .12"':""}/>`;
			if(c.marking&&c.ref==="L1")s+=`<circle cx="-.68" cy="-.35" r=".13" fill="#f7f7e7"><title>VOUT marking side / provisional footprint</title></circle>`;
			if(c.ref.startsWith("SW"))s+=`<circle r=".94" fill="#333e42" stroke="#839295" stroke-width=".07"/>`;
			if(c.ref==="D2")s+=`<rect x="-.7" y="-.4" width=".42" height=".8" fill="#ee7d77"/><rect x="-.21" y="-.4" width=".42" height=".8" fill="#6bca88"/><rect x=".28" y="-.4" width=".42" height=".8" fill="#78b4f4"/>`;
			s+="</g>"}
			if(!["J2","J3"].includes(c.ref))s+=`<text x="${c.x}" y="${fmt(c.y+(c.ref==="D2"?-1.6:.17))}" text-anchor="middle" font-size="${/^(U|SW|J|X)/.test(c.ref)?.55:.36}" fill="white" stroke="#26352e" stroke-width=".07" paint-order="stroke">${esc(c.ref==="D2"?"RGB":c.ref)}</text>`;
		}
		s+=`<path d="M-.15 ${CUT} H${W+.15}" stroke="#ffc871" stroke-width=".1" stroke-dasharray=".5 .22"/><text x="${W/2}" y="${CUT-.27}" text-anchor="middle" font-size=".54" fill="#fff1c6" stroke="#183d37" stroke-width=".08" paint-order="stroke">CUT ${CUT}</text>`;
		return s;
	}
	function svg(plots){
		const pitch=W+3.3,margin=2,viewW=plots.length*pitch+margin*2-3.3,viewH=L+10.4,px=Math.round(viewW*30);
		let s=`<svg xmlns="http://www.w3.org/2000/svg" width="${px}" height="${Math.round(viewH*30)}" viewBox="0 0 ${fmt(viewW)} ${fmt(viewH)}" role="img">
<title>RP2350ss 14.8 mm RGB — actual partial routing</title>
<desc>Generated from the same pad, trace and via geometry as the KiCad board. In1.Cu shows unfilled GND zone boundaries, not a filled plane. Not for fabrication.</desc>
<defs><pattern id="zoneHatch" width=".55" height=".55" patternUnits="userSpaceOnUse" patternTransform="rotate(45)"><path d="M0 0 V.55" stroke="#4cba9c" stroke-opacity=".58" stroke-width=".11"/></pattern></defs>
<rect width="100%" height="100%" fill="#f7f9fb"/><g font-family="DejaVu Sans,Arial,sans-serif" fill="#203944">
<text x="${viewW/2}" y="1.7" font-size="1.18" font-weight="bold" text-anchor="middle">RP2350ss · 14.8 mm RGB</text>
<text x="${viewW/2}" y="3" font-size=".66" text-anchor="middle" fill="#a44231">PARTIAL ROUTING / NOT FOR FABRICATION</text>`;
		for(let i=0;i<plots.length;i++){
			const layer=plots[i],x=margin+i*pitch;
			s+=`<text x="${x+W/2}" y="4.4" text-anchor="middle" font-size=".72" font-weight="bold">${layerTitle[layer]}</text><g transform="translate(${x} 5.1)">${plot(layer)}</g>`;
		}
		s+=`<text x="${viewW/2}" y="${L+6.65}" text-anchor="middle" font-size=".63">${R.validation.nonGroundComplete}/${R.validation.nonGroundTotal} non-GND nets · ${R.tracks.length} segments · ${R.vias.length} vias</text><text x="${viewW/2}" y="${L+7.8}" text-anchor="middle" font-size=".59">62.5 mm · cut ${CUT} mm · b zone unfilled · dashed red = keepout</text><text x="${viewW/2}" y="${L+9}" text-anchor="middle" font-size=".58" fill="#a44231">${R.selection?.name==="0116-cc-r1-relocation-and-npth-clearance"?"Provisional land patterns; not verified for fabrication.":"Provisional land patterns; KiCad ERC/DRC not run."}</text></g></svg>\n`;return s;
	}
	const files={"RP2350ss-14.8-rgb.kicad_pcb":board,"RP2350ss-14.8-rgb-layers.svg":svg(["assembly",...pcbLayers]),"RP2350ss-14.8-rgb-front.svg":svg(["assembly"])};
	for(const [i,l] of pcbLayers.entries())files[`RP2350ss-14.8-rgb-layer-${"abcd"[i]}.svg`]=svg([l]);
	// 生成した基板ファイル内の件数・ネットIDを照合する。
	const assert=(cond,msg)=>{if(!cond)throw Error(msg)};
	assert((board.match(/\(footprint /g)||[]).length===M.components.length,"footprints");assert((board.match(/\(segment /g)||[]).length===R.tracks.length,"segments");assert((board.match(/\(via /g)||[]).length===R.vias.length,"vias");assert((board.match(/\(zone /g)||[]).length===2+3*(R.keepouts||[]).length+(R.topKeepouts||[]).length,"zones");
	let depth=0;for(const t of board.match(/"(?:\\.|[^"\\])*"|[()]|[^\s()]+/g)){if(t==="(")depth++;if(t===")")depth--;assert(depth>=0,"unbalanced")}assert(depth===0,"unbalanced end");
	return files;
}
const fs=require("node:fs"),path=require("node:path");const p=__dirname;const M=JSON.parse(fs.readFileSync(path.join(p,"pcb-14.8-rgb-model.json"),"utf8"));const R=JSON.parse(fs.readFileSync(path.join(p,"pcb-14.8-rgb-routes.json"),"utf8"));const out=exportModel(M,R);for(const [n,s] of Object.entries(out))fs.writeFileSync(path.join(p,n),s);
// SVGと同名のPNGも生成する（Playwrightのchromiumで描画）。利用できない環境では警告のみで終了する。
function svgToPng(dir,names){
	const script=`const fs=require("node:fs"),path=require("node:path");let pw;try{pw=require("playwright")}catch(e){pw=require(path.join(process.env.PW_FALLBACK||"/opt/node22/lib/node_modules","playwright"))}
(async()=>{const b=await pw.chromium.launch(),pg=await b.newPage({deviceScaleFactor:1});for(const n of JSON.parse(process.argv[2])){await pg.setContent('<body style="margin:0;background:#fff">'+fs.readFileSync(path.join(process.argv[1],n),"utf8")+'</body>');const e=await pg.$("svg");await e.screenshot({path:path.join(process.argv[1],n.replace(/\\.svg$/,".png"))})}await b.close()})().catch(e=>{console.error(e.message);process.exit(1)})`;
	const r=require("node:child_process").spawnSync(process.execPath,["-e",script,dir,JSON.stringify(names)],{stdio:["ignore","inherit","inherit"]});
	if(r.status!==0)console.error("warning: PNG generation failed; SVG files were written");
}
svgToPng(p,Object.keys(out).filter(n=>n.endsWith(".svg")));
