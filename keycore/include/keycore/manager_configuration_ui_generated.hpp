#pragma once
// scripts/sync_manager_configuration_ui.py で生成する。直接編集しない。
namespace keycore { namespace manager_configuration_ui_detail {
static constexpr char after[]=R"HTML("><title>KeyCore Manager</title><style>:root{color-scheme:light dark;--bg:#f2f5f8;--surface:#fff;--ink:#182331;--muted:#45566b;--line:#c5cfdb;--accent:#174d91;--accent-ink:#fff;--focus:#175bb5;font:16px/1.5 system-ui,sans-serif;color:var(--ink);background:var(--bg)}
@media(prefers-color-scheme:dark){:root{--bg:#151b23;--surface:#202a36;--ink:#eff3f8;--muted:#bdc9d7;--line:#586a80;--accent:#a5c9ff;--accent-ink:#14243c;--focus:#a5c9ff}}
*,*::before,*::after{box-sizing:border-box}
body{margin:0;padding:clamp(12px,3vw,32px)}
main{max-width:1000px;margin:auto;min-width:0}
h1{font-size:1.65rem;letter-spacing:-.02em;margin:0 0 12px}
#editor{display:grid;grid-template-columns:repeat(3,minmax(0,1fr));gap:12px;padding:clamp(12px,2.5vw,24px);border:1px solid var(--line);border-radius:12px;background:var(--surface);min-width:0}
#editor>*{grid-column:1/-1;min-width:0;max-width:100%;margin:0}
#editor>button{grid-column:auto}
#editor h2{font-size:1.2rem}
#editor h3{font-size:1.05rem;padding-top:12px;border-top:1px solid var(--line)}
p{color:var(--muted);overflow-wrap:anywhere}
fieldset,details{min-inline-size:0;max-width:100%;margin:12px 0;padding:12px;border:1px solid var(--line);border-radius:8px}
legend,summary{font-weight:600;overflow-wrap:anywhere}
summary{cursor:pointer}
label{display:inline-flex;align-items:center;flex-wrap:wrap;gap:6px;max-width:100%;margin:4px 8px 4px 0}
input,select,textarea,button{font:inherit;color:var(--ink);min-width:0;max-width:100%;border:1px solid var(--line);border-radius:6px;background:var(--surface);padding:7px 10px}
input[type=number]{width:8em}
input[type=file]{width:100%;overflow:hidden}
textarea{width:100%;resize:vertical;white-space:pre-wrap;overflow-wrap:anywhere;font:14px/1.5 ui-monospace,monospace}
button{font-weight:600;cursor:pointer;min-height:40px;overflow-wrap:anywhere;white-space:normal}
button:not(:disabled):hover{border-color:var(--accent)}
button:not(:disabled):active{background:var(--accent);color:var(--accent-ink)}
button:disabled,input:disabled,select:disabled,textarea:disabled{opacity:.55;cursor:not-allowed}
button:focus-visible,input:focus-visible,select:focus-visible,textarea:focus-visible,summary:focus-visible{outline:3px solid var(--focus);outline-offset:2px}
#editor [role=status]{padding:10px 12px;border:1px solid var(--line);border-left:4px solid var(--accent);border-radius:6px;color:var(--ink);font-weight:600}
#editor ul{padding-left:1.5em;white-space:pre-wrap;overflow-wrap:anywhere}
#editor ul:empty{display:none}
[hidden]{display:none!important}
@media(max-width:600px){#editor{grid-template-columns:repeat(2,minmax(0,1fr))}label{display:flex;margin-right:0}fieldset,details{padding:9px}}
@media(max-width:360px){#editor{grid-template-columns:minmax(0,1fr)}}

#editor .key-layout{margin:12px 0;padding:12px;border:1px solid var(--line);border-radius:8px}
#editor .key-layout h3{border:0;padding:0;margin:0}
.keyboard-halves{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:18px}
.keyboard-half{min-width:0}
.keyboard-half>p{margin:4px 0;font-weight:600}
.keyboard-row{display:grid;grid-template-columns:repeat(6,minmax(0,1fr));gap:4px;margin:4px 0}
.keyboard-row.thumbs{grid-template-columns:repeat(4,minmax(0,1fr));padding-inline-start:20%}
.keyboard-half+ .keyboard-half .thumbs{padding-inline-start:0;padding-inline-end:20%}
.keyboard-row button{display:grid;align-content:center;justify-items:center;min-width:0;min-height:50px;padding:4px;font-size:.8rem;line-height:1.2;overflow-wrap:anywhere}
.keyboard-row button small{font-size:.72rem;color:var(--muted);font-weight:400}
.keyboard-row button[aria-pressed=true]{border:2px solid var(--accent);padding:3px;background:var(--accent);color:var(--accent-ink)}
.keyboard-row button[aria-pressed=true] small{color:inherit}
@media(max-width:800px){.keyboard-halves{grid-template-columns:minmax(0,1fr);gap:8px}}

.manager-navigation{display:grid;grid-template-columns:repeat(4,minmax(0,1fr));gap:6px;margin:12px 0}
.manager-navigation button[aria-pressed=true]{background:var(--accent);color:var(--accent-ink);border-color:var(--accent)}
.manager-state{margin:8px 0 0;padding:8px 10px;background:var(--bg);border-radius:6px;font-weight:600}
@media(max-width:600px){.manager-navigation{grid-template-columns:repeat(2,minmax(0,1fr))}}
</style></head><body><main><h1>KeyCore Manager</h1><div id="editor"></div></main><script>'use strict';
function ss44Positions(){
 const positions=[];
 for(let row=0;row<3;row++){
  for(let col=0;col<6;col++){const x=5-col,y=row+(col===5?.5:col===0?.25:0);positions.push({id:row*6+col,x,y});}
  for(let col=0;col<6;col++){const x=8+col,y=row+(col===5?.5:col===0?.25:0);positions.push({id:22+row*6+col,x,y});}
 }
 for(let col=0;col<4;col++){const y=3+(col===0?.5:col===1?.25:0);positions.push({id:18+col,x:6.5-col,y});positions.push({id:40+col,x:7.5+col,y});}
 return positions.sort((a,b)=>Math.floor(a.y)-Math.floor(b.y)||a.x-b.x);
}
function crc32(bytes){let c=0xffffffff;for(const b of bytes){c^=b;for(let i=0;i<8;i++)c=(c>>>1)^((c&1)?0xedb88320:0);}return (~c)>>>0;}
function validate(a,layers){const [u,m,l,f]=a;return a.length===4&&a.every(x=>Number.isInteger(x)&&x>=0&&x<=255)&&l<layers&&f<=2&&!(f===2&&(u||m||l))&&(!u||(u>=4&&u<224))&&!(l&&(m||(u&&f!==1)))&&!(f===1&&(!u||(!m&&!l)));}
function decode(bytes){
 if(bytes.length<20)throw Error('ファイルが短すぎます。');
 const v=new DataView(bytes.buffer,bytes.byteOffset,bytes.byteLength),layers=bytes[5],keys=v.getUint16(6,true),board=v.getUint32(8,true);
 if(String.fromCharCode(...bytes.slice(0,4))!=='KCKM'||bytes[4]!==1||layers<1||layers>32||keys<1||bytes.length!==16+4*keys*layers)throw Error('未対応の形式またはサイズです。');
 if(v.getUint32(bytes.length-4,true)!==crc32(bytes.subarray(0,-4)))throw Error('CRCが一致しません。');
 const actions=[];for(let p=12;p<bytes.length-4;p+=4){const a=Array.from(bytes.subarray(p,p+4));if(!validate(a,layers))throw Error('不正なアクションがあります。');actions.push(a);}
 return {keys,layers,board,actions};
}
function encode(m){
 if(!Number.isInteger(m.keys)||m.keys<1||m.keys>65535||!Number.isInteger(m.layers)||m.layers<1||m.layers>32||m.actions.length!==m.keys*m.layers||!Number.isInteger(m.board)||m.board<0||m.board>0xffffffff)throw Error('不正な設定です。');
 const b=new Uint8Array(16+4*m.actions.length),v=new DataView(b.buffer);b.set([75,67,75,77,1,m.layers]);v.setUint16(6,m.keys,true);v.setUint32(8,m.board,true);
 m.actions.forEach((a,i)=>{if(!validate(a,m.layers))throw Error('不正なアクションです。');b.set(a,12+4*i);});v.setUint32(b.length-4,crc32(b.subarray(0,-4)),true);return b;
}
function describeDance(data,m){
 const v=new DataView(data.buffer,data.byteOffset,data.byteLength);
 if(data.length<16||(data.length-16)%32||String.fromCharCode(...data.slice(0,4))!=='KCTD'||data[4]!==1||data[5]!==m.layers||v.getUint16(6,true)!==m.keys||v.getUint32(8,true)!==m.board||v.getUint32(data.length-4,true)!==crc32(data.subarray(0,-4)))throw Error('Tap Dance画像の形式・CRCが不正です。');
 const rows=[];let last=-1;
 for(let off=12;off<data.length-4;off+=32){
  const key=v.getUint16(off,true),layer=data[off+2],count=data[off+4],mask=data[off+5],term=v.getUint16(off+6,true),id=layer*m.keys+key;
  if(key>=m.keys||layer>=m.layers||id<=last||data[off+3]||count<1||count>3||(mask>>(count-1)))throw Error('Tap Dance割当が不正です。');
  last=id;
  const action=(at,used)=>{const a=Array.from(data.slice(off+at,off+at+4));if(!validate(a,m.layers)||a[3]||(!used&&a.some(Boolean)))throw Error('Tap DanceのActionが不正です。');return a.join('/');};
  const taps=[];for(let j=0;j<3;j++){const a=action(8+4*j,j<count);if(j<count)taps.push(a);}
  const hold=action(20,true),extra=[];for(let j=0;j<2;j++){const used=!!(mask&(1<<j)),a=action(24+4*j,used);if(used)extra.push((j+2)+'回Hold '+a);}
  rows.push('L'+layer+' Key '+key+': Tap '+taps.join(', ')+'; Hold '+hold+(extra.length?'; '+extra.join(', '):'')+'; '+(term?term+'ms':'既定時間'));
 }
 return rows.length?'Tap Dance '+rows.length+'割当（Usage/Mod/Layer/Flags）\n'+rows.join('\n'):'Tap Dance 割当なし';
}
function danceRows(data,m){
 describeDance(data,m);const v=new DataView(data.buffer,data.byteOffset,data.byteLength),rows=[];
 for(let off=12;off<data.length-4;off+=32){
  const action=n=>Array.from(data.slice(off+n,off+n+4)),count=data[off+4],mask=data[off+5];
  rows.push({key:v.getUint16(off,true),layer:data[off+2],term:v.getUint16(off+6,true),taps:Array.from({length:count},(_,i)=>action(8+4*i)),hold:action(20),multiHolds:[mask&1?action(24):null,mask&2?action(28):null]});
 }
 return rows;
}
function encodeDance(rows,m){
 const integer=(n,max)=>Number.isInteger(n)&&n>=0&&n<=max,action=a=>Array.isArray(a)&&validate(a,m.layers)&&a[3]===0;
 if(!Array.isArray(rows)||rows.length>32||!m.board)throw Error('Tap Danceの割当数または機種が不正です。');
 const ids=new Set();
 for(const r of rows){
  if(!r||typeof r!=='object'||Array.isArray(r)||Object.keys(r).sort().join(',')!=='hold,key,layer,multiHolds,taps,term'||!integer(r.key,m.keys-1)||!integer(r.layer,m.layers-1)||!integer(r.term,65535)||!Array.isArray(r.taps)||r.taps.length<1||r.taps.length>3||!r.taps.every(action)||!action(r.hold)||!Array.isArray(r.multiHolds)||r.multiHolds.length!==2||!r.multiHolds.every((a,i)=>a===null||(i+2<=r.taps.length&&action(a))))throw Error('Tap Dance割当の形式が不正です。');
  const id=r.layer*m.keys+r.key;if(ids.has(id))throw Error('Tap Dance割当が重複しています。');ids.add(id);
 }
 const data=new Uint8Array(16+32*rows.length),v=new DataView(data.buffer);data.set([75,67,84,68,1,m.layers]);v.setUint16(6,m.keys,true);v.setUint32(8,m.board,true);
 [...rows].sort((a,b)=>a.layer-b.layer||a.key-b.key).forEach((r,i)=>{
  const off=12+32*i;v.setUint16(off,r.key,true);data[off+2]=r.layer;data[off+4]=r.taps.length;v.setUint16(off+6,r.term,true);
  r.taps.forEach((a,j)=>data.set(a,off+8+4*j));data.set(r.hold,off+20);
  r.multiHolds.forEach((a,j)=>{if(a!==null){data[off+5]|=1<<j;data.set(a,off+24+4*j);}});
 });
 v.setUint32(data.length-4,crc32(data.subarray(0,-4)),true);describeDance(data,m);return data;
}
const KeyCoreInputExtensions=(()=>{
const fail=()=>{ throw new Error('入力拡張の設定形式または割当が不正です。'); };
const uint=(n,max)=>Number.isInteger(n)&&n>=0&&n<=max, usage=n=>uint(n,223)&&n>=4;
const bits=(n,max)=>typeof n==='bigint'&&n>=0n&&n<=max;
function crc32(bytes){ let c=0xffffffff; for(const b of bytes){ c^=b; for(let i=0;i<8;i++){ c=(c>>>1)^((c&1)?0xedb88320:0); } } return (~c)>>>0; }
function geometry(g){
if(!g||!uint(g.board,0xffffffff)||!g.board||!uint(g.keys,64)||!g.keys||!uint(g.layers,32)||!g.layers||!bits(g.reserved,(1n<<64n)-1n)){ fail(); }
return {keyMask:(1n<<BigInt(g.keys))-1n,layerMask:(1n<<BigInt(g.layers))-1n};
}
function validate(c,g){
const {keyMask,layerMask}=geometry(g);
const layer=n=>uint(n,0xffffffff)&&n!==0&&(BigInt(n)&~layerMask)===0n, byte=n=>uint(n,255);
if(!c||(c.tapOnPress!==undefined&&typeof c.tapOnPress!=='boolean')||(c.tappingTerm!==undefined&&!uint(c.tappingTerm,10000))||(c.debounceMs!==undefined&&!uint(c.debounceMs,100))||!Array.isArray(c.combos)||c.combos.length>16||!Array.isArray(c.steps)||c.steps.length>64||!Array.isArray(c.triggers)||c.triggers.length>8||!Array.isArray(c.overrides)||c.overrides.length>32||!uint(c.comboTerm,100)||!c.comboTerm){ fail(); }
let used=g.reserved;
for(let i=0;i<c.combos.length;i++){
const r=c.combos[i]; if(!r||!bits(r.keys,keyMask)||(r.keys&g.reserved)||!layer(r.layers)||!usage(r.usage)||!byte(r.mods)){ fail(); }
let count=0; for(let k=r.keys;k;k&=k-1n){ count++; } if(count<2||count>4){ fail(); }
for(let j=0;j<i;j++){ const o=c.combos[j]; if((r.layers&o.layers)&&(r.keys&o.keys)){ fail(); } }
used|=r.keys;
}
let macros=[];
if(c.macros!==undefined){
if(!Array.isArray(c.macros)||!c.macros.length||c.macros.length>8||c.macroKey!==64){ fail(); } macros=c.macros;
}else if(c.steps.length){ macros=[{key:c.macroKey,count:c.steps.length}]; }
else if(c.macroKey!==64){ fail(); }
let offset=0;
for(const m of macros){
if(!m||!uint(m.key,g.keys-1)||(used&(1n<<BigInt(m.key)))||!uint(m.count,c.steps.length-offset)||!m.count){ fail(); }
used|=1n<<BigInt(m.key);
const held=new Set(); let wait=0;
for(const s of c.steps.slice(offset,offset+m.count)){
if(!s||!uint(s.op,2)||!byte(s.usage)||!byte(s.mods)||!uint(s.ms,5000)){ fail(); }
if(s.op===2){ if(s.usage||s.mods||!s.ms||(wait+=s.ms)>20000){ fail(); } continue; }
if(s.ms||(s.usage&&!usage(s.usage))||(!s.usage&&!s.mods)){ fail(); }
const id=s.usage*256+s.mods;
if(s.op===0){ if(held.has(id)||held.size===8){ fail(); } held.add(id); }
else if(!held.delete(id)){ fail(); }
}
if(held.size){ fail(); } offset+=m.count;
}
if(offset!==c.steps.length){ fail(); }
for(const t of c.triggers){
if(!t||!uint(t.key,g.keys-1)||!byte(t.mods)||!uint(t.layer,g.layers-1)||(!t.mods&&!t.layer)||!uint(t.timeout,60000)||!t.timeout||(used&(1n<<BigInt(t.key)))){ fail(); } used|=1n<<BigInt(t.key);
}
for(const r of c.overrides){
if(!r||!usage(r.trigger)||!usage(r.replacement)||!byte(r.required)||!r.required||!byte(r.forbidden)||!byte(r.suppress)||!byte(r.replacementMods)||(r.required&r.forbidden)||(r.suppress&~r.required)||!layer(r.layers)){ fail(); }
}
}
function length(nc,ns,nt,nr){ return 24+16*nc+6*ns+8*nt+12*nr; }
function expand(c){
if(!c||!Array.isArray(c.macros)||!c.macros.some(m=>m&&m.repeat!==undefined)){ return c; }
if(c.macros.length>8||!Array.isArray(c.steps)||c.steps.length>64){ fail(); }
const macros=[],steps=[]; let offset=0;
for(const m of c.macros){
if(!m||!uint(m.count,c.steps.length-offset)||!m.count){ fail(); }
const repeat=m.repeat===undefined?1:m.repeat;
if(!uint(repeat,64)||!repeat||steps.length+m.count*repeat>64){ fail(); }
const part=c.steps.slice(offset,offset+m.count); offset+=m.count;
for(let i=0;i<repeat;i++){ steps.push(...part); }
macros.push({key:m.key,count:m.count*repeat});
}
if(offset!==c.steps.length){ fail(); } return {...c,macros,steps};
}
function encode(c,g){
validate(c,g); c=expand(c); validate(c,g); const nc=c.combos.length,ns=c.steps.length,nt=c.triggers.length,nr=c.overrides.length;
const bytes=new Uint8Array(length(nc,ns,nt,nr)),v=new DataView(bytes.buffer);
bytes.set([75,67,73,88,c.tapOnPress?5:c.debounceMs?4:c.tappingTerm?3:c.macros?2:1,g.keys,g.layers,(c.debounceMs??0)|(c.tapOnPress?128:0)]); v.setUint32(8,g.board,true); bytes.set([nc,ns,nt,nr,c.comboTerm,c.macroKey],12); v.setUint16(18,c.tappingTerm??0,true);
let p=20;
for(const r of c.combos){ v.setBigUint64(p,r.keys,true); v.setUint32(p+8,r.layers,true); bytes.set([r.usage,r.mods],p+12); p+=16; }
let next=0,slot=0;
for(let i=0;i<c.steps.length;i++){ const s=c.steps[i]; bytes.set([s.op,s.usage,s.mods],p); if(c.macros&&slot<c.macros.length&&i===next){ bytes[p+3]=c.macros[slot].key+1; next+=c.macros[slot++].count; } v.setUint16(p+4,s.ms,true); p+=6; }
for(const t of c.triggers){ bytes.set([t.key,t.mods,t.layer],p); v.setUint32(p+4,t.timeout,true); p+=8; }
for(const r of c.overrides){ bytes.set([r.trigger,r.required,r.forbidden,r.suppress,r.replacement,r.replacementMods],p); v.setUint32(p+8,r.layers,true); p+=12; }
v.setUint32(p,crc32(bytes.subarray(0,p)),true); return bytes;
}
function decode(bytes,g){
geometry(g);
if(!(bytes instanceof Uint8Array)||bytes.length<24||bytes.length>1112||String.fromCharCode(...bytes.subarray(0,4))!=='KCIX'||(bytes[4]<1||bytes[4]>5)||bytes[5]!==g.keys||bytes[6]!==g.layers){ fail(); }
const v=new DataView(bytes.buffer,bytes.byteOffset,bytes.byteLength),nc=bytes[12],ns=bytes[13],nt=bytes[14],nr=bytes[15];
const term=v.getUint16(18,true),debounce=bytes[7]&127,tap=!!(bytes[7]&128); if((bytes[4]<3&&term)||(bytes[4]===3&&!term)||term>10000||(bytes[4]<4&&debounce)||(bytes[4]===4&&!debounce)||debounce>100||tap!==(bytes[4]===5)){ fail(); }
if(v.getUint32(8,true)!==g.board||nc>16||ns>64||nt>8||nr>32||bytes.length!==length(nc,ns,nt,nr)||v.getUint32(bytes.length-4,true)!==crc32(bytes.subarray(0,-4))){ fail(); }
const c={combos:[],steps:[],triggers:[],overrides:[],comboTerm:bytes[16],macroKey:bytes[17]}; if(term)c.tappingTerm=term; if(debounce)c.debounceMs=debounce; if(tap)c.tapOnPress=true; let p=20;
for(let i=0;i<nc;i++,p+=16){ if(bytes[p+14]||bytes[p+15]){ fail(); } c.combos.push({keys:v.getBigUint64(p,true),layers:v.getUint32(p+8,true),usage:bytes[p+12],mods:bytes[p+13]}); }
if(bytes[4]===2){ if(!ns||c.macroKey!==64){ fail(); } c.macros=[]; }
else if(bytes[4]>=3&&ns&&c.macroKey===64){ c.macros=[]; }
for(let i=0;i<ns;i++,p+=6){
const marker=bytes[p+3];
if(c.macros){ if(marker){ if(c.macros.length===8||marker>g.keys){ fail(); } c.macros.push({key:marker-1,count:0}); } if(!c.macros.length){ fail(); } c.macros[c.macros.length-1].count++; }
else if(marker){ fail(); }
c.steps.push({op:bytes[p],usage:bytes[p+1],mods:bytes[p+2],ms:v.getUint16(p+4,true)});
}
for(let i=0;i<nt;i++,p+=8){ if(bytes[p+3]){ fail(); } c.triggers.push({key:bytes[p],mods:bytes[p+1],layer:bytes[p+2],timeout:v.getUint32(p+4,true)}); }
for(let i=0;i<nr;i++,p+=12){ if(bytes[p+6]||bytes[p+7]){ fail(); } c.overrides.push({trigger:bytes[p],required:bytes[p+1],forbidden:bytes[p+2],suppress:bytes[p+3],replacement:bytes[p+4],replacementMods:bytes[p+5],layers:v.getUint32(p+8,true)}); }
validate(c,g); return c;
}
return Object.freeze({encode,decode});
})();
if(typeof module!=='undefined'&&module.exports){ module.exports=KeyCoreInputExtensions; }
const configurationSizes=[1952,3072],extensionGeometry={board:0x53533434,keys:44,layers:5,reserved:(1n<<18n)|(1n<<20n)|(1n<<21n)};
function configurationHeader(image){return image[4]===2?24:16;}
function configurationDance(image){const start=configurationHeader(image)+896;return image.subarray(start,start+new DataView(image.buffer,image.byteOffset,image.byteLength).getUint32(12,true));}
function configurationExtensions(image){const start=configurationHeader(image)+896+configurationDance(image).length;return image.subarray(start,start+(image[4]===2?new DataView(image.buffer,image.byteOffset,image.byteLength).getUint32(16,true):0));}
function configurationMap(image){
if(!(image instanceof Uint8Array)||!configurationSizes.includes(image.length)||String.fromCharCode(...image.slice(0,4))!=='KCHI'||image[4]!==configurationSizes.indexOf(image.length)+1||image.slice(5,8).some(Boolean)){throw Error('Invalid KCHI');}
const v=new DataView(image.buffer,image.byteOffset,image.byteLength),n=v.getUint32(12,true),header=configurationHeader(image),ext=header===24?v.getUint32(16,true):0;
if(v.getUint32(8,true)!==896||n<16||n>1040||(n-16)%32||ext>1112||(ext&&ext<24)||(header===24&&image.slice(20,24).some(Boolean))||image.slice(header+896+n+ext).some(Boolean)){throw Error('Invalid KCHI sizes');}
const map=decode(image.subarray(header,header+896));
if(map.board!==0x53533434||map.layers!==5||map.keys!==44){throw Error('Invalid SS44 image');}
describeDance(configurationDance(image),map);if(ext){KeyCoreInputExtensions.decode(configurationExtensions(image),extensionGeometry);}
return map;
}
function configurationPack(version,map,dance,extensions){
if((version!==1&&version!==2)||(version===1&&extensions.length)||dance.length>1040||extensions.length>1112){throw Error('Invalid configuration parts');}
const image=new Uint8Array(configurationSizes[version-1]),v=new DataView(image.buffer);image.set([75,67,72,73,version]);
const offset=configurationHeader(image);v.setUint32(8,896,true);v.setUint32(12,dance.length,true);if(version===2)v.setUint32(16,extensions.length,true);
image.set(encode(map),offset);image.set(dance,offset+896);image.set(extensions,offset+896+dance.length);configurationMap(image);return image;
}
function configurationExtensionRows(image){
const data=configurationExtensions(image),c=data.length?KeyCoreInputExtensions.decode(data,extensionGeometry):{combos:[],steps:[],triggers:[],overrides:[],comboTerm:30,macroKey:64};
return JSON.stringify(c,(_,v)=>typeof v==='bigint'?String(v):v,2);
}
function configurationEncodeExtensions(text){
const c=JSON.parse(text);if(!c||!Array.isArray(c.combos)){throw Error('Invalid KCIX');}
for(const r of c.combos){if(!r||typeof r.keys!=='string'||!/^(0|[1-9][0-9]{0,19})$/.test(r.keys)){throw Error('Invalid key mask');}r.keys=BigInt(r.keys);}
const data=KeyCoreInputExtensions.encode(c,extensionGeometry);
return data.length===24&&c.comboTerm===30&&c.macroKey===64&&!c.tappingTerm&&!c.debounceMs&&!c.tapOnPress?new Uint8Array(0):data;
}
async function configurationPrepare(post,base,candidate){
configurationMap(base);configurationMap(candidate);if(base.length!==candidate.length){throw Error('Image version mismatch');}
if(base[4]===1){const body=new Uint8Array(base.length*2);body.set(base);body.set(candidate,base.length);return post('configuration-prepare-edit',body,8);}
const token=await post('configuration-prepare-base',base,8);if(!token.some(Boolean)){throw Error('Invalid base token');}
const body=new Uint8Array(8+candidate.length);body.set(token);body.set(candidate,8);return post('configuration-prepare-candidate',body,8);
}
function configurationResponseSize(response,size){const n=Number(response.headers.get('Content-Length'));if(response.headers.get('Content-Length')!==String(n)||!(Array.isArray(size)?size.includes(n):size===n)){throw Error('Invalid response size');}return n;}

function configurationHistoryResult(data){const code=data[0];if(data.length!==1||!Number.isInteger(code)||code<1||code>10){throw Error('Invalid history operation result');}return code;}
async function configurationReadResponse(response,size,current){
let reader=null;
try{
if(!current()||response.status!==200||response.headers.get('Content-Type')!=='application/octet-stream'){throw Error('HTTP operation failed');}
const n=configurationResponseSize(response,size),data=new Uint8Array(n);let offset=0;
if(response.body){reader=response.body.getReader();for(;;){const {value,done}=await reader.read();if(!current()){throw Error('Invalid response');}if(done){break;}if(!(value instanceof Uint8Array)||value.length>n-offset){throw Error('Invalid response');}data.set(value,offset);offset+=value.length;}}
if(offset!==n){throw Error('Invalid response');}return data;
}catch(error){if(reader){reader.cancel().catch(()=>{});}else if(response.body){response.body.cancel().catch(()=>{});}throw error;}
finally{if(reader){reader.releaseLock();}}
}
function mountConfigurationEditor(root,csrf){
if(!root||typeof csrf!=='string'||!/^[0-9a-f]{32}$/.test(csrf)||globalThis.location.protocol!=='http:'){throw Error('Invalid Manager context');}
const doc=root.ownerDocument,el=(tag,text='')=>{const e=doc.createElement(tag);e.textContent=text;return e;};
const read=el('button','現用設定を読み込む'),prepare=el('button','変更を予約'),commit=el('button','物理承認後にRAM適用'),cancel=el('button','予約を取消'),status=el('p','未取得'),edit=el('button','編集を反映');
const save=el('button','Flash保存を予約'),check=el('button','保存結果を確認'),history=el('button','履歴・プロファイル'),discard=el('button','未適用の編集候補を破棄');
const importFile=el('input'),importButton=el('button','KCHIを編集候補に読み込む');importFile.type='file';importFile.accept='.kchi,application/octet-stream';
const layer=el('select'),key=el('select'),changes=el('ul'),fields=[],dance=el('textarea'),danceEdit=el('button','Tap Dance編集を反映');
const keyLayout=el('section'),keyButtons=[];keyLayout.setAttribute('class','key-layout');keyLayout.setAttribute('aria-label','SS44物理キー配置');
const usageNames=new Map([[0,'なし'],[0x87,'ろ'],[0x88,'かな'],[0x89,'円'],[0x8a,'変換'],[0x8b,'無変換']]);
for(const [start,names] of [[4,Array.from('ABCDEFGHIJKLMNOPQRSTUVWXYZ')],[30,Array.from('1234567890')],[40,['Enter','Esc','Backspace','Tab','Space','-','=','[',']','Backslash','Non-US #',';','Quote','Grave',',','.','/','Caps Lock']],[58,Array.from({length:12},(_,i)=>'F'+(i+1))],[70,['Print Screen','Scroll Lock','Pause','Insert','Home','Page Up','Delete','End','Page Down','Right','Left','Down','Up']]]){names.forEach((name,i)=>usageNames.set(start+i,name));}
const usageName=u=>usageNames.get(u)||'HID '+u;
const modifiers=m=>['Ctrl','Shift','Alt','GUI','RCtrl','RShift','RAlt','RGUI'].filter((_,i)=>m&(1<<i)).join('+');
function actionName(a){const [u,m,l,f]=a;if(f===2){return '透過';}if(f===1){return usageName(u)+' / '+(l?'L'+l:modifiers(m));}if(l){return 'L'+l;}if(!u){return m?modifiers(m):'無効';}return (m?modifiers(m)+'+':'')+usageName(u);}
const named=el('fieldset'),kind=el('select'),usage=el('select'),target=el('select'),namedEdit=el('button','キー割当を編集候補に反映'),modFields=[];
function option(select,value,label){const o=el('option',label);o.value=String(value);select.append(o);}
for(const [value,label] of [['normal','通常キー / 修飾 / 無効'],['modtap','Mod Tap'],['layertap','Layer Tap'],['layer','レイヤー保持'],['transparent','透過']]){option(kind,value,label);}
option(usage,0,'なし');for(let u=4;u<224;u++){option(usage,u,usageName(u)+' ('+u+')');}for(let l=1;l<5;l++){option(target,l,'Layer '+l);}
const modPanel=el('div');for(const name of ['Ctrl','Shift','Alt','GUI','RCtrl','RShift','RAlt','RGUI']){const f=el('input');f.type='checkbox';f.checked=false;modFields.push(f);modPanel.append(labeled(name,f));}
named.append(el('legend','キー割当'),el('p','選択したキーの編集候補。キー・レイヤーの選択を変えると未反映の入力欄はリセットされます。'),labeled('割当の種類',kind),labeled('キー名',usage),labeled('保持レイヤー',target),modPanel,namedEdit);
function syncNamed(editing){kind.disabled=namedEdit.disabled=!editing;usage.disabled=!editing||!['normal','modtap','layertap'].includes(kind.value);target.disabled=!editing||!['layer','layertap'].includes(kind.value);for(const f of modFields){f.disabled=!editing||!['normal','modtap'].includes(kind.value);}}
function setNamed(a){const [u,m,l,f]=a;kind.value=f===2?'transparent':f===1?(l?'layertap':'modtap'):l?'layer':'normal';usage.value=String(u);target.value=String(l||1);modFields.forEach((f,i)=>{f.checked=!!(m&(1<<i));});}
function namedAction(){const u=Number(usage.value),l=Number(target.value),m=modFields.reduce((v,f,i)=>v|(f.checked?1<<i:0),0);if(usage.value!==String(u)||target.value!==String(l)||!Number.isInteger(l)||l<1||l>4){throw Error('Invalid selection');}switch(kind.value){case 'normal':return [u,m,0,0];case 'modtap':return [u,m,0,1];case 'layertap':return [u,0,l,1];case 'layer':return [0,0,l,0];case 'transparent':return [0,0,0,2];default:throw Error('Invalid action kind');}}
kind.onchange=()=>{if(!kind.disabled){syncNamed(true);}};
const halves=el('div');halves.setAttribute('class','keyboard-halves');keyLayout.append(el('h3','物理キー配置'),el('p','上面視のキー順。狭い画面では左右を縦に表示します。表示は選択中レイヤーの編集候補です。'),halves);
const positions=ss44Positions();
for(const side of [0,1]){const half=el('div');half.setAttribute('class','keyboard-half');half.append(el('p',side?'右手':'左手'));for(let row=0;row<4;row++){const line=el('div');line.setAttribute('class',row===3?'keyboard-row thumbs':'keyboard-row');for(const p of positions.filter(p=>Math.floor(p.id/22)===side&&Math.floor(p.y)===row)){const button=el('button'),caption=el('span'),ident=el('small',String(p.id));button.type='button';button.setAttribute('data-key-id',String(p.id));button.append(caption,ident);button.onclick=()=>{if(button.disabled){return;}key.value=String(p.id);display();};keyButtons.push({id:p.id,button,caption});line.append(button);}half.append(line);}halves.append(half);}
function displayLayout(map){const selected=Number(key.value),offset=Number(layer.value)*44;for(const {id,button,caption} of keyButtons){const label=map?actionName(map.actions[offset+id]):'—';caption.textContent=label;button.setAttribute('aria-label','キー '+id+' '+label);button.setAttribute('title','キー '+id+' '+label);button.setAttribute('aria-pressed',String(id===selected));}}
dance.rows=12;dance.cols=60;dance.maxLength=65536;
const danceTiming=el('fieldset'),danceBinding=el('select'),danceTerm=el('input'),danceTimingEdit=el('button','Tap Dance時間を編集候補に反映');
danceTerm.type='number';danceTerm.min='0';danceTerm.max='65535';danceTerm.step='1';
danceTiming.append(el('legend','Tap Dance個別判定時間'),el('p','登録済み割当を選択して時間だけを変更します。0はボード既定値、1〜65535msは個別時間です。'),labeled('対象割当',danceBinding),labeled('判定時間 (ms)',danceTerm),danceTimingEdit,el('p','新規割当・削除・アクション変更は下の専用欄または詳細JSONで行います。最大32件。key, layer, term, taps（1〜3）, hold, multiHolds（2/3回目、未指定null）。Actionは[Usage,Mod,Layer,Flags]。空配列で全削除。'));
let danceBindings=[];
const danceFull=el('details'),danceKey=el('select'),danceLayer=el('select'),danceCount=el('select'),fullTerm=el('input'),danceApply=el('button','Tap Dance割当を編集候補に反映'),danceRemove=el('button','選択したTap Dance割当を削除'),fullState=el('p');
options(danceKey,44);options(danceLayer,5);for(let n=1;n<=3;n++){option(danceCount,n,n+'回');}fullTerm.type='number';fullTerm.min='0';fullTerm.max='65535';fullTerm.step='1';
function danceActionEditor(title,optional){const panel=el('fieldset'),u=el('select'),l=el('select'),enabled=el('input'),mods=[];enabled.type='checkbox';option(u,0,'なし');for(let n=4;n<224;n++){option(u,n,usageName(n)+' ('+n+')');}option(l,0,'なし');for(let n=1;n<5;n++){option(l,n,'Layer '+n);}panel.append(el('legend',title));if(optional){panel.append(labeled(title+'を指定',enabled));}panel.append(labeled(title+' キー名',u),labeled(title+' 保持レイヤー',l));const row=el('div');for(const name of ['Ctrl','Shift','Alt','GUI','RCtrl','RShift','RAlt','RGUI']){const f=el('input');f.type='checkbox';mods.push(f);row.append(labeled(title+' '+name,f));}panel.append(row);
function set(a){enabled.checked=!!a;const [key,mask,layer]=a||[0,0,0,0];u.value=String(key);l.value=String(layer);mods.forEach((f,i)=>{f.checked=!!(mask&(1<<i));});}
function sync(editing,shown){panel.hidden=!shown;enabled.disabled=!editing||!shown;const active=editing&&shown&&(!optional||enabled.checked);l.disabled=!active;u.disabled=!active||l.value!=='0';for(const f of mods){f.disabled=u.disabled;}}
function get(){if(optional&&!enabled.checked){return null;}const layer=Number(l.value),key=Number(u.value),mask=mods.reduce((v,f,i)=>v|(f.checked?1<<i:0),0);if(l.value!==String(layer)||u.value!==String(key)){throw Error('Invalid dance action');}return layer?[0,0,layer,0]:[key,mask,0,0];}
l.onchange=enabled.onchange=()=>{if(!l.disabled||!enabled.disabled){syncDanceFull(!danceApply.disabled);}};return {panel,set,sync,get};}
const tapEditors=[1,2,3].map(n=>danceActionEditor('Tap '+n,false)),holdEditor=danceActionEditor('Hold 1',false),multiEditors=[2,3].map(n=>danceActionEditor('Hold '+n,true));
danceFull.append(el('summary','Tap Dance割当の新規登録・編集・削除'),el('p','キーとレイヤーを選択して割当を編集します。未反映の入力欄は対象選択変更・別の設定編集反映・読戻し時にリセットされます。削除は編集候補だけに作用します。'),labeled('Dance対象キー',danceKey),labeled('Dance対象レイヤー',danceLayer),fullState,labeled('Tap回数',danceCount),labeled('Dance判定時間 (ms)',fullTerm));for(const e of [...tapEditors,holdEditor,...multiEditors]){danceFull.append(e.panel);}danceFull.append(danceApply,danceRemove);danceTiming.append(danceFull);
function fullBinding(){return danceBindings.find(r=>String(r.key)===danceKey.value&&String(r.layer)===danceLayer.value);}
function showDanceFull(){const r=fullBinding();fullState.textContent=r?'既存割当を編集':'新規割当（未登録）';danceCount.value=String(r?r.taps.length:1);fullTerm.value=String(r?r.term:0);tapEditors.forEach((e,i)=>e.set(r?r.taps[i]:null));holdEditor.set(r?r.hold:null);multiEditors.forEach((e,i)=>e.set(r?r.multiHolds[i]:null));}
function syncDanceFull(editing){const count=Number(danceCount.value);for(const f of [danceKey,danceLayer,danceCount,fullTerm,danceApply]){f.disabled=!editing;}danceRemove.disabled=!editing||!fullBinding();tapEditors.forEach((e,i)=>e.sync(editing,i<count));holdEditor.sync(editing,true);multiEditors.forEach((e,i)=>e.sync(editing,i+2<=count));}
danceKey.onchange=danceLayer.onchange=()=>{if(!danceKey.disabled){showDanceFull();syncDanceFull(true);}};danceCount.onchange=()=>{if(!danceCount.disabled){syncDanceFull(true);}};
const extPanel=el('section'),extensions=el('textarea'),extensionsEdit=el('button','入力拡張編集を反映');extensions.rows=16;extensions.cols=60;extensions.maxLength=65536;extPanel.hidden=true;
const timing=el('fieldset'),timingEdit=el('button','入力時間を編集候補に反映'),advanced=el('details'),policy=el('select');
for(const [value,label] of [['hold','Hold優先（従来）'],['tap','Tap優先（高速入力向け）']]){const option=el('option',label);option.value=value;policy.append(option);}
const timingSpecs=[['tappingTerm','Tap Hold判定時間 (ms)',0,10000,0],['debounceMs','デバウンス時間 (ms)',0,100,0],['comboTerm','Combo同時押し受付時間 (ms)',1,100,30]];
const timingFields=timingSpecs.map(([name,label,min,max])=>{const f=el('input');f.type='number';f.min=String(min);f.max=String(max);f.step='1';return f;});
timing.append(el('legend','入力時間設定'),el('p','Tap Holdとデバウンスの0はボード既定値。Comboは1〜100ms。物理承認時間は変えません。'),el('p','Hold優先は別キー押下でHoldを確定。Tap優先は判定時間未満の別キー押下で先にTapを送ります。修飾/レイヤーを使う場合は判定時間以上押してください。'));
timingFields.forEach((f,i)=>{const row=el('div');row.append(labeled(timingSpecs[i][1],f));timing.append(row);});timing.append(labeled('Tap Holdの割込み方針',policy),timingEdit);
advanced.append(el('summary','詳細設定 (KCIX JSON)'),el('p','Comboのkeysは10進数文字列の物理キービット集合。Macro opは0=Press/1=Release/2=Wait。One ShotとOverrideも同時編集できます。'),extensions,extensionsEdit);
extPanel.append(timing,advanced);
let active=true,busy=false,baseline=null,draft=null,reservation=null,controller=null,dirty=false,saving=false,confirmed=false,recovering=false;
function labeled(name,input){const label=el('label',name+' ');input.setAttribute('aria-label',name);label.append(input);return label;}
function options(select,count){for(let i=0;i<count;i++){const o=el('option',String(i));o.value=String(i);select.append(o);}}
for(let i=0;i<4;i++){const field=el('input');field.type='number';field.min='0';field.max='255';field.step='1';fields.push(field);}
options(layer,5);options(key,44);status.setAttribute('role','status');
function sync(){history.disabled=!active||busy||!!reservation||dirty;const editing=active&&!busy&&!!draft&&!reservation&&!recovering;read.disabled=!active||busy||!!reservation||(dirty&&!recovering);discard.disabled=!active||busy||!!reservation||!dirty;discard.hidden=!dirty;prepare.disabled=!editing||!dirty;commit.disabled=!active||busy||!reservation;save.disabled=!editing||dirty;check.disabled=!active||busy||!reservation||!confirmed;commit.disabled=commit.disabled||confirmed;cancel.disabled=commit.disabled;commit.textContent=saving?'物理承認後にFlash保存':'物理承認後にRAM適用';edit.disabled=danceEdit.disabled=importButton.disabled=importFile.disabled=!editing;for(const f of [layer,key,...fields,dance]){f.disabled=!editing;}for(const {button} of keyButtons){button.disabled=!editing;}syncNamed(editing);syncDanceFull(editing);danceBinding.disabled=!editing||!danceBindings.length;danceTerm.disabled=danceTimingEdit.disabled=danceBinding.disabled;extPanel.hidden=!draft||draft[4]!==2;extensions.disabled=extensionsEdit.disabled=timingEdit.disabled=!editing||extPanel.hidden;for(const f of [...timingFields,policy]){f.disabled=timingEdit.disabled;}syncNavigation();}
function clear(){baseline=draft=reservation=null;dirty=saving=confirmed=recovering=false;changes.replaceChildren();danceBindings=[];danceBinding.replaceChildren();danceTerm.value='';showDanceFull();dance.value=extensions.value='';importFile.value='';policy.value='hold';for(const f of [...fields,...timingFields]){f.value='';}setNamed([0,0,0,0]);displayLayout(null);}
function showChanges(){const before=configurationMap(baseline),after=configurationMap(draft);changes.replaceChildren();after.actions.forEach((a,i)=>{if(a.some((v,j)=>v!==before.actions[i][j])){const keyId=i%44,previous=before.actions[i],item=el('li','Layer '+Math.floor(i/44)+' / '+(keyId<22?'左手':'右手')+' Key '+keyId+': '+actionName(previous)+' → '+actionName(a));item.setAttribute('title',previous.join(',')+' → '+a.join(','));changes.append(item);}});const a=configurationDance(baseline),b=configurationDance(draft);if(a.length!==b.length||a.some((v,i)=>v!==b[i])){changes.append(el('li','Tap Dance: '+describeDance(a,before)+' → '+describeDance(b,after)));}const x=configurationExtensions(baseline),y=configurationExtensions(draft);if(x.length!==y.length||x.some((v,i)=>v!==y[i])){changes.append(el('li','入力拡張: '+configurationExtensionRows(baseline)+' → '+configurationExtensionRows(draft)));}}
function displayDanceTerm(){const selected=danceBindings.find(r=>r.layer+':'+r.key===danceBinding.value);danceTerm.value=selected?String(selected.term):'';}
function displayDance(){const previous=danceBinding.value;danceBindings=danceRows(configurationDance(draft),configurationMap(draft));danceBinding.replaceChildren();for(const r of danceBindings){const option=el('option','Layer '+r.layer+' / Key '+r.key);option.value=r.layer+':'+r.key;danceBinding.append(option);}if(danceBindings.length){danceBinding.value=danceBindings.some(r=>r.layer+':'+r.key===previous)?previous:danceBinding.children[0].value;}displayDanceTerm();showDanceFull();dance.value=JSON.stringify(danceBindings,null,2);extensions.value=draft[4]===2?configurationExtensionRows(draft):'';const c=extensions.value?JSON.parse(extensions.value):null;timingFields.forEach((f,i)=>{const [name,,,,fallback]=timingSpecs[i];f.value=c?String(c[name]??fallback):'';});policy.value=c&&c.tapOnPress?'tap':'hold';}
function display(){const map=configurationMap(draft);const a=map.actions[Number(layer.value)*44+Number(key.value)];fields.forEach((f,i)=>{f.value=String(a[i]);});setNamed(a);displayLayout(map);}
async function post(path,body,size){
const c=new AbortController();controller=c;const timer=setTimeout(()=>c.abort(),5000);
try{
const r=await fetch('/api/v1/'+path,{method:'POST',headers:{'Content-Type':'application/octet-stream','X-KeyCore-CSRF':csrf},body,credentials:'same-origin',mode:'same-origin',cache:'no-store',redirect:'error',referrerPolicy:'same-origin',signal:c.signal});
return await configurationReadResponse(r,size,()=>active&&!c.signal.aborted);
}finally{clearTimeout(timer);controller=null;}
}
async function run(task,failure){if(!active||busy){return;}busy=true;sync();try{await task();}catch(e){if(active){if(typeof failure==='function'){failure();}else{clear();status.textContent=failure;}}}finally{busy=false;sync();}}
read.onclick=()=>{if(read.disabled){return;}if(recovering){return run(async()=>{const image=await post('configuration',new Uint8Array(0),configurationSizes);configurationMap(image);if(recovering==='save-prepare'){baseline=image;draft=image.slice();dirty=recovering=false;showChanges();display();displayDance();status.textContent='現用RAM設定を取得。保存予約を再操作できます。Flash保存状態は別です。';return;}if(recovering==='commit'&&image.length===draft.length&&image.every((b,i)=>b===draft[i])){baseline=image;draft=image.slice();dirty=recovering=false;showChanges();display();displayDance();status.textContent='現用RAM設定を取得。適用候補と読戻しが一致しました。Flash保存状態は別です。';return;}if(image.length!==baseline.length||image.some((b,i)=>b!==baseline[i])){status.textContent='現用RAM設定が変更されています。候補を明示破棄してから再読込みしてください。';return;}recovering=false;status.textContent='現用RAM設定を取得。変更前画像が一致したため編集候補を保持しました。予約結果が不明な場合は期限後に手動で再予約してください。';},()=>{status.textContent='再読込み失敗。編集候補を保持しています。';});}return run(async()=>{clear();const image=await post('configuration',new Uint8Array(0),configurationSizes);configurationMap(image);baseline=image;draft=image.slice();display();displayDance();status.textContent='現用RAM設定を取得。';},'取得失敗。再接続。');};
discard.onclick=()=>{if(discard.disabled){return;}if(recovering){clear();status.textContent='編集候補を破棄しました。本体設定を再読込みしてください。';sync();return;}draft=baseline.slice();dirty=false;importFile.value='';showChanges();display();displayDance();status.textContent='未適用の編集候補を破棄しました。本体設定は変更していません。';sync();};
layer.onchange=key.onchange=()=>{if(!key.disabled){display();}};
function applyAction(a){const map=configurationMap(draft),i=Number(layer.value)*44+Number(key.value);if(!map.actions[i]||!validate(a,map.layers)){throw Error('Invalid action');}map.actions[i]=a;const next=draft.slice();next.set(encode(map),configurationHeader(next));configurationMap(next);draft=next;dirty=draft.some((b,i)=>b!==baseline[i]);showChanges();display();status.textContent=dirty?'編集済み（未適用）。':'変更なし。';}
function currentAction(){return configurationMap(draft).actions[Number(layer.value)*44+Number(key.value)];}
namedEdit.onclick=()=>{if(namedEdit.disabled){return;}try{if(fields.some((f,i)=>f.value!==String(currentAction()[i]))){status.textContent='詳細数値に未反映の編集があります。';return;}applyAction(namedAction());}catch(e){status.textContent='割当値が不正です。';}sync();};
edit.onclick=()=>{if(edit.disabled){return;}try{if(namedAction().some((v,i)=>v!==currentAction()[i])){status.textContent='キー割当欄に未反映の編集があります。';return;}applyAction(fields.map(f=>f.valueAsNumber));}catch(e){status.textContent='割当値が不正です。';}sync();};
function editDanceFull(remove){if(danceApply.disabled||(remove&&danceRemove.disabled)){return;}try{const map=configurationMap(draft),rows=danceRows(configurationDance(draft),map);if(dance.value!==JSON.stringify(rows,null,2)||(draft[4]===2&&extensions.value!==configurationExtensionRows(draft))){status.textContent='詳細設定JSONに未反映の編集があります。先に詳細設定を反映してください。';return;}const selected=danceBindings.find(r=>r.layer+':'+r.key===danceBinding.value);if(selected&&danceTerm.value!==String(selected.term)){status.textContent='個別判定時間に未反映の編集があります。';return;}const k=Number(danceKey.value),l=Number(danceLayer.value),count=Number(danceCount.value),term=fullTerm.valueAsNumber;if(danceKey.value!==String(k)||danceLayer.value!==String(l)||!Number.isInteger(k)||k<0||k>=map.keys||!Number.isInteger(l)||l<0||l>=map.layers){throw Error('Invalid dance target');}const index=rows.findIndex(r=>r.key===k&&r.layer===l);if(remove){if(index<0){throw Error('Invalid delete');}rows.splice(index,1);}else{if(!Number.isInteger(count)||count<1||count>3||!Number.isInteger(term)||term<0||term>65535){throw Error('Invalid dance options');}const r={key:k,layer:l,term,taps:tapEditors.slice(0,count).map(e=>e.get()),hold:holdEditor.get(),multiHolds:multiEditors.map((e,i)=>i+2<=count?e.get():null)};if(index<0){rows.push(r);}else{rows[index]=r;}}const next=configurationPack(draft[4],map,encodeDance(rows,map),configurationExtensions(draft));draft=next;dirty=draft.some((b,i)=>b!==baseline[i]);showChanges();displayDance();status.textContent=dirty?'Tap Dance割当を編集済み（未適用）。':'変更なし。';}catch(e){status.textContent='Tap Dance割当が不正です。';}sync();}
danceApply.onclick=()=>editDanceFull(false);danceRemove.onclick=()=>editDanceFull(true);
danceBinding.onchange=()=>{if(!danceBinding.disabled){displayDanceTerm();}};
danceTimingEdit.onclick=()=>{if(danceTimingEdit.disabled){return;}try{const map=configurationMap(draft),rows=danceRows(configurationDance(draft),map),term=danceTerm.valueAsNumber;if(dance.value!==JSON.stringify(rows,null,2)||(draft[4]===2&&extensions.value!==configurationExtensionRows(draft))){status.textContent='詳細設定JSONに未反映の編集があります。先に詳細設定を反映してください。';return;}const row=rows.find(r=>r.layer+':'+r.key===danceBinding.value);if(!row||!Number.isInteger(term)||term<0||term>65535){throw Error('Invalid dance timing');}row.term=term;const next=configurationPack(draft[4],map,encodeDance(rows,map),configurationExtensions(draft));draft=next;dirty=draft.some((b,i)=>b!==baseline[i]);showChanges();displayDance();status.textContent=dirty?'Tap Dance時間を編集済み（未適用）。':'変更なし。';}catch(e){status.textContent='Tap Dance判定時間が不正です。';}sync();};
danceEdit.onclick=()=>{if(danceEdit.disabled){return;}try{if(dance.value.length>65536){throw Error('Input too long');}const data=encodeDance(JSON.parse(dance.value),configurationMap(draft));const next=configurationPack(draft[4],configurationMap(draft),data,configurationExtensions(draft));draft=next;dirty=draft.some((b,i)=>b!==baseline[i]);showChanges();displayDance();status.textContent=dirty?'編集済み（未適用）。':'変更なし。';}catch(e){status.textContent='Tap Dance割当が不正です。';}sync();};
extensionsEdit.onclick=()=>{if(extensionsEdit.disabled){return;}try{if(extensions.value.length>65536){throw Error('Input too long');}const next=configurationPack(2,configurationMap(draft),configurationDance(draft),configurationEncodeExtensions(extensions.value));draft=next;dirty=draft.some((b,i)=>b!==baseline[i]);showChanges();displayDance();status.textContent=dirty?'編集済み（未適用）。':'変更なし。';}catch(e){status.textContent='入力拡張割当が不正です。';}sync();};
timingEdit.onclick=()=>{if(timingEdit.disabled){return;}try{const text=configurationExtensionRows(draft);if(extensions.value!==text){status.textContent='詳細設定JSONに未反映の編集があります。先に詳細設定を反映してください。';return;}const c=JSON.parse(text);timingFields.forEach((f,i)=>{const [name,,min,max]=timingSpecs[i],n=f.valueAsNumber;if(!Number.isInteger(n)||n<min||n>max){throw Error('Invalid timing');}c[name]=n;});if(policy.value!=='hold'&&policy.value!=='tap'){throw Error('Invalid policy');}c.tapOnPress=policy.value==='tap';const next=configurationPack(2,configurationMap(draft),configurationDance(draft),configurationEncodeExtensions(JSON.stringify(c)));draft=next;dirty=draft.some((b,i)=>b!==baseline[i]);showChanges();displayDance();status.textContent=dirty?'入力時間を編集済み（未適用）。':'変更なし。';}catch(e){status.textContent='入力時間が不正です。';}sync();};
importButton.onclick=async()=>{
if(importButton.disabled){return;}
const file=importFile.files&&importFile.files[0];if(!file||!configurationSizes.includes(file.size)||(draft[4]===1&&file.size!==1952)){status.textContent='SS44用KCHIを選択。';return;}
const c=new AbortController();controller=c;busy=true;sync();
const size=file.size,image=new Uint8Array(size);let reader=null,kept=false;
const cancel=()=>{if(reader){reader.cancel().catch(()=>{});}};
c.signal.addEventListener('abort',cancel,{once:true});
try{
reader=file.stream().getReader();let offset=0;
for(;;){const {value,done}=await reader.read();if(!active||c.signal.aborted){throw Error('Import closed');}if(done){break;}if(!(value instanceof Uint8Array)||value.length>size-offset){throw Error('Invalid KCHI length');}image.set(value,offset);offset+=value.length;}
if(offset!==size){throw Error('Invalid KCHI length');}
const map=configurationMap(image);
draft=draft[4]===2&&image[4]===1?configurationPack(2,map,configurationDance(image),configurationExtensions(draft)):image;
kept=draft===image;dirty=draft.some((b,i)=>b!==baseline[i]);showChanges();display();displayDance();status.textContent=dirty?'KCHI読込み済み（未適用）。':'変更なし。';
}catch(e){cancel();if(active){status.textContent='KCHIが不正です。';}}
finally{c.signal.removeEventListener('abort',cancel);if(reader){reader.releaseLock();}if(!kept){image.fill(0);}controller=null;busy=false;importFile.value='';sync();}
};
prepare.onclick=()=>{if(prepare.disabled){return;}return run(async()=>{const id=await configurationPrepare(post,baseline,draft);if(!id.some(Boolean)){throw Error('Invalid reservation');}reservation=id;status.textContent='予約済み。30秒以内に新規物理承認しRAM適用。';},()=>{recovering=true;status.textContent='予約失敗。編集候補を保持しています。現用設定を再読込みして照合してください。';});};
function saveResult(code){if(code===1){confirmed=true;status.textContent='保存処理中。結果を確認してください。';return;}reservation=null;saving=confirmed=false;if(code===2||code===3){status.textContent=code===2?'Flash保存完了。':'保存済み（変更なし）。';}else{clear();status.textContent=code===9?'保存競合。確定履歴・保護・容量を確認してください。容量不足の場合、未保存のRAM変更を失うことに注意し、確定済みRAM設定に戻してから不要な未保護履歴を明示削除してください。':'保存未完了・不明 ('+code+')。再送せず本体を確認。';}}
save.onclick=()=>{if(save.disabled){return;}return run(async()=>{const id=await post('history-save-prepare-edit',baseline,8);if(!id.some(Boolean)){throw Error('Invalid reservation');}reservation=id;saving=true;status.textContent='保存予約済み。30秒以内に新規物理承認。';},()=>{recovering='save-prepare';status.textContent='保存予約失敗。現用RAM設定を保持しています。予約結果不明のため、再読込みが成功するまで再予約しないでください。';});};
function saveUnknown(){confirmed=true;status.textContent='保存結果不明。確定・取消を再送せず、結果を確認してください。確認できない場合は再入場してください。';}
check.onclick=()=>{if(check.disabled){return;}return run(async()=>saveResult(configurationHistoryResult(await post('history-status',reservation,1))),saveUnknown);};
commit.onclick=()=>{if(commit.disabled||!reservation){return;}return run(async()=>{if(saving){saveResult(configurationHistoryResult(await post('history-commit',reservation,1)));return;}const id=reservation;reservation=null;await post('configuration-commit',id,0);const actual=await post('configuration',new Uint8Array(0),draft.length);configurationMap(actual);if(actual.some((b,i)=>b!==draft[i])){throw Error('Readback mismatch');}baseline=actual;draft=actual.slice();dirty=false;showChanges();display();displayDance();status.textContent='RAM適用・読戻し一致。Flashには保存していません。';},saving?saveUnknown:()=>{recovering='commit';status.textContent='適用結果未確認。候補を保持し、再送せず現用RAM設定を再読込みしてください。';});};
cancel.onclick=()=>{if(cancel.disabled||!reservation){return;}return run(async()=>{await post(saving?'history-cancel':'configuration-cancel',reservation,0);reservation=null;saving=confirmed=false;status.textContent='予約を取消しました。';},saving?saveUnknown:()=>{reservation=null;recovering=true;status.textContent='取消結果未確認。候補を保持し、再送せず現用RAM設定を再読込みしてください。';});};
history.onclick=()=>{if(history.disabled){return;}return run(async()=>{await post('ui-close',new Uint8Array(0),0);active=false;clear();root.replaceChildren();location.assign('/history');},'切替失敗。再入場してください。');};
const row=el('div'),layerLabel=labeled('Layer ID',layer),keyLabel=labeled('Key ID',key),inputPage=el('section'),inputUnavailable=el('p');inputPage.append(inputUnavailable,extPanel);row.append(layerLabel,keyLabel,keyLayout,inputPage);const values=el('div');values.append(named,el('p','詳細数値入力（上級者向け。Flags: 0=通常、1=Dual、2=透過。下の編集反映ボタンを使用）'));fields.forEach((f,i)=>values.append(labeled(['HID Usage','Modifier mask','Target layer','Flags'][i],f)));
const danceHeading=el('h3','Tap Dance'),importHeading=el('h3','Vial移行済みKCHI'),importDescription=el('p','変換済みKCHI。');
const intro=el('div'),navigation=el('nav'),summary=el('p'),sections=new Map();navigation.setAttribute('class','manager-navigation');navigation.setAttribute('aria-label','設定区分');summary.setAttribute('class','manager-state');let selectedSection='keymap';
for(const [id,label] of [['keymap','キーマップ'],['input','入力時間・拡張'],['dance','Tap Dance'],['import','インポート']]){const b=el('button',label);b.type='button';b.onclick=()=>{if(!active){return;}selectedSection=id;syncNavigation();};sections.set(id,b);navigation.append(b);}
function syncNavigation(){const showKey=selectedSection==='keymap',showInput=selectedSection==='input';row.hidden=!showKey&&!showInput;for(const e of [layerLabel,keyLabel,keyLayout,values,edit]){e.hidden=!showKey;}inputPage.hidden=!showInput;inputUnavailable.hidden=!extPanel.hidden;inputUnavailable.textContent=draft?'この設定形式は入力拡張に対応していません。':'現用設定を読み込んでください。';for(const e of [danceHeading,danceTiming,dance,danceEdit]){e.hidden=selectedSection!=='dance';}for(const e of [importHeading,importDescription,importFile,importButton]){e.hidden=selectedSection!=='import';}for(const [id,b] of sections){b.disabled=!active;b.setAttribute('aria-pressed',String(id===selectedSection));}summary.textContent=!active?'操作終了':busy?'通信中':reservation?(saving?(confirmed?'Flash保存結果の確認が必要':'Flash保存予約中'):'RAM適用予約中'):!draft?'現用設定未取得':recovering?'操作結果未確認：現用RAMとの再照合が必要':dirty?'RAM未適用の編集候補あり':'取得したRAM設定と候補が一致（Flash保存状態は別）';}
intro.append(el('p','RAM適用・明示保存。編集区分を切り替えても候補と予約は保持します。履歴枠や容量が不足する場合は、編集前に履歴・プロファイル画面で確認し、不要な未保護履歴を明示削除してください。'),navigation,summary,discard);
root.replaceChildren(el('h2','SS44 キーマップ編集'),intro,read,row,values,edit,danceHeading,danceTiming,dance,danceEdit,el('h3','変更一覧'),changes,prepare,commit,cancel,status,save,check,importHeading,importDescription,importFile,importButton,history);setNamed([0,0,0,0]);showDanceFull();displayLayout(null);sync();
return {clear(){active=false;if(controller){controller.abort();}clear();root.replaceChildren();sync();}};
}
const editor=mountConfigurationEditor(document.getElementById('editor'),document.querySelector('meta[name=keycore-csrf]').content);
window.addEventListener('pagehide',()=>editor.clear());
document.addEventListener('visibilitychange',()=>{if(document.hidden)editor.clear();});
</script></body></html>)HTML";
static constexpr char hash[]="PDUQzeGa7N+c+z9gd2+uivoLqK4aqcwANwjwMqes59M=";
static constexpr char styleHash[]="nCjQhTbUPLzxx9omSJsw2VNiTwUeRgFWfOPBiDwvvsU=";
}}
