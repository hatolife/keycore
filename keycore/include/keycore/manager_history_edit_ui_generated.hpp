#pragma once
// scripts/sync_manager_history_ui.py で生成する。直接編集しない。
namespace keycore { namespace manager_history_edit_ui_detail {
static constexpr char after[]=R"HTML("><title>KeyCore History</title></head><body><main id="history"></main><script>'use strict';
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
function createHistoryHttpRequest(csrf,mode){
const protocol=globalThis.location?.protocol;
if(typeof csrf!=='string'||!/^[0-9a-f]{32}$/.test(csrf)||!((mode==='basic'&&protocol==='http:')||(mode==='secure'&&protocol==='https:'&&globalThis.isSecureContext))){throw Error('Invalid Manager context');}
let pending=null;
async function request(packet){
if(pending||!(packet instanceof Uint8Array)||packet.length!==16||packet[0]!==1||packet[1]<20||packet[1]>23||packet[3]){throw Error('Invalid history request');}
if(packet[1]===23&&(!new DataView(packet.buffer,packet.byteOffset,packet.byteLength).getUint32(4,true)||packet.slice(8).some(Boolean))){throw Error('Invalid capacity request');}
const controller=new AbortController();pending=controller;
const timer=setTimeout(()=>controller.abort(),5000);
let response=null,reader=null;
try{
response=await fetch('/api/v1/history-diagnostic',{method:'POST',headers:{'Content-Type':'application/octet-stream','X-KeyCore-CSRF':csrf},body:packet,credentials:'same-origin',mode:'same-origin',cache:'no-store',redirect:'error',referrerPolicy:'same-origin',signal:controller.signal});
if(controller.signal.aborted){throw Error('History unavailable');}
if(packet[1]!==20&&response.status===409){throw new HistoryRevisionChanged();}
if(response.status!==200||response.headers.get('Content-Type')!=='application/octet-stream'||response.headers.get('Content-Length')!=='16'){throw Error('History unavailable');}
if(!response.body){throw Error('Missing history body');}
const data=new Uint8Array(16);let offset=0;reader=response.body.getReader();
for(;;){
const {value,done}=await reader.read();
if(controller.signal.aborted){throw Error('History unavailable');}
if(done){break;}
if(!(value instanceof Uint8Array)||value.length>data.length-offset){throw Error('Invalid history response');}
data.set(value,offset);offset+=value.length;
}
if(offset!==data.length){throw Error('Invalid history response');}
return data;
}catch(error){
if(reader){reader.cancel().catch(()=>{});}else if(response?.body){response.body.cancel().catch(()=>{});}
throw error;
}finally{if(reader){reader.releaseLock();}clearTimeout(timer);pending=null;}
}
request.abort=()=>{if(pending){pending.abort();}};
return request;
}
class HistoryRevisionChanged extends Error{}

function createHistoryManager(request){
if(typeof request!=='function'){throw Error('Invalid history transport');}
let epoch=0,sequence=0,busy=false;
const decoder=new TextDecoder('utf-8',{fatal:true,ignoreBOM:true});
function current(e){if(e!==epoch){throw Error('Stale history session');}}
async function exchange(e,op,revision=0,index=0,part=0){
current(e);const packet=new Uint8Array(16),v=new DataView(packet.buffer);
packet.set([1,op,++sequence&255]);v.setUint32(4,revision,true);packet[8]=index;packet[9]=part;
const r=await request(packet);current(e);
if(!(r instanceof Uint8Array)||r.length!==16||r[0]!==1||r[1]!==op||r[2]!==packet[2]||r[3]){throw Error('Invalid history response');}
return r;
}
async function info(e){
const r=await exchange(e,20),v=new DataView(r.buffer,r.byteOffset,r.byteLength);
const [source,history,profiles,historyCount,profileCount,ready,max,kib]=r.slice(4,12),revision=v.getUint32(12,true);
if(source>6||ready>1||max!==10||kib!==48||(source===0&&ready)){throw Error('Invalid history geometry');}
if(source!==0&&(!profiles||history+profiles>max||historyCount>history||profileCount>profiles||(source===1&&(revision||historyCount||profileCount))||((source===2||source===6)&&(revision!==1||historyCount||profileCount!==1))||([3,4,5].includes(source)&&(!revision||!profileCount)))){throw Error('Invalid history state');}
return {raw:r.slice(),value:Object.freeze(ready?{source,history,profiles,historyCount,profileCount,ready:true,max,kib,revision}:{source,ready:false,max,kib})};
}
async function refresh(){
if(busy){throw Error('History read in progress');}
busy=true;const e=epoch;
try{
const {raw,value}=await info(e),entries=[],ids=new Set();let capacity=null;
if(value.ready){
for(let i=0;i<value.historyCount+value.profileCount;i++){
const r=await exchange(e,21,value.revision,i),v=new DataView(r.buffer,r.byteOffset,r.byteLength),id=v.getUint32(10,true),flags=r[14],length=r[15];
if(v.getUint32(4,true)!==value.revision){throw new HistoryRevisionChanged();}
if(r[8]!==i||r[9]||!id||ids.has(id)||flags>15||length>32||((flags&2)&&!(flags&1))){throw Error('Invalid history entry');}
const bytes=new Uint8Array(32);
for(let part=0;part<4;part++){
const n=await exchange(e,22,value.revision,i,part);
if(new DataView(n.buffer,n.byteOffset,n.byteLength).getUint32(4,true)!==value.revision){throw new HistoryRevisionChanged();}
bytes.set(n.slice(8),part*8);
}
if(bytes.slice(length).some(Boolean)){throw Error('Invalid history name padding');}
const name=decoder.decode(bytes.slice(0,length));
if(/[\u0000-\u001f\u007f-\u009f]/u.test(name)){throw Error('Invalid history name');}
ids.add(id);entries.push(Object.freeze({id,flags,name}));
}
if(entries.filter(x=>x.flags&1).length!==value.profileCount||entries.filter(x=>x.flags&2).length!==(value.profileCount?1:0)){throw Error('Invalid history counts');}
if(value.source===5){const r=await exchange(e,23,value.revision),v=new DataView(r.buffer,r.byteOffset,r.byteLength),used=v.getUint32(8,true),total=v.getUint32(12,true);if(v.getUint32(4,true)!==value.revision||total!==20192||used<32||used>total){throw Error('Invalid history capacity');}capacity=Object.freeze({used,total});}
const after=await info(e);
if(!raw.slice(4).every((b,i)=>b===after.raw[i+4])){throw new HistoryRevisionChanged();}
}
current(e);return Object.freeze({diagnostic:value,entries:Object.freeze(entries),...(capacity?{capacity}:{})});
}finally{busy=false;}
}
return {refresh,invalidate(){++epoch;if(typeof request.abort==='function'){request.abort();}}};
}
function historyCompactResizeEstimate(data,h,p,deleted){
const header=32,min=976,max=3112,used=data.capacity.used,total=data.capacity.total,left=data.entries.length-deleted;
const low=Math.max(header+left*min,used-deleted*max),high=Math.min(header+left*max,used-deleted*min);
const before=header+max*(data.diagnostic.history+data.diagnostic.profiles),after=header+max*(h+p);
return '使用量 '+used+' → '+(low===high?String(low):low+'〜'+high)+' / '+total+' B、全枠最大 '+before+' → '+after+' B'+(after>total?'（満杯前に容量不足の可能性）':'');
}
function mountHistoryEditor(root,csrf){
const client=createHistoryManager(createHistoryHttpRequest(csrf,'basic')),doc=root.ownerDocument,el=(tag,text='')=>{const e=doc.createElement(tag);e.textContent=text;return e;};
const read=el('button','一覧を読込む'),back=el('button','設定編集に戻る'),status=el('p','未取得'),list=el('ul');
const item=el('select'),action=el('select'),name=el('input'),evict=el('select'),hist=el('input'),profiles=el('input'),remove=el('select'),preview=el('p');
const reserve=el('button','操作を予約'),commit=el('button','物理承認後に確定'),cancel=el('button','取消'),check=el('button','結果確認');
name.type='text';name.maxLength=32;remove.multiple=true;remove.size=5;hist.type=profiles.type='number';hist.min='0';profiles.min='1';hist.max=profiles.max='10';
const kinds=['名称変更','保護切替','プロファイル複製','現用プロファイル切替','履歴から復元','削除','保存数変更','新保存形式へ移行','旧保存形式へ復帰'];
const option=(value,text)=>{const o=el('option',text);o.value=String(value);return o;};kinds.slice(0,7).forEach((label,i)=>action.append(option(i,label)));
function label(text,input){const x=el('label',text+' ');x.append(input);return x;}
let active=true,busy=false,snapshot=null,id=null,pending=false,uncertain=false,controller=null;
const trialRead=el('button','RAM試験候補を取得'),trialReserve=el('button','RAM操作を予約'),trialCommit=el('button','物理承認後にRAM適用'),trialCancel=el('button','RAM予約を取消'),trialCheck=el('button','RAM状態を確認'),trialDiscard=el('button','試験候補を破棄'),trialRestore=el('button','元の設定への復帰を選択'),trialKeep=el('button','試験設定を維持して編集画面へ'),trialDiff=el('ul');
let trial=null;
const align=(n,a)=>Math.ceil(n/a)*a,need=(h,p)=>(2*align(align(32+2016*(h+p)+12,256)+256,4096)+8192)/1024;
const describe=x=>((x.flags&1)?'プロファイル':'履歴')+' #'+x.id+' '+(x.name||'（名称なし）')+((x.flags&2)?' [現用]':'')+((x.flags&4)?' [保護]':'')+((x.flags&8)?' [復帰必須]':'');
const removable=x=>!(x.flags&14);
function clearList(){snapshot=null;list.replaceChildren();item.replaceChildren();evict.replaceChildren();remove.replaceChildren();preview.textContent='';}
function sync(){const locked=!active||busy||!!id||uncertain||!!trial;read.disabled=locked;back.disabled=!active||busy||!!id||!!(trial&&!trial.unknown);reserve.disabled=locked||!snapshot;commit.disabled=!active||busy||!id||pending||uncertain;cancel.disabled=commit.disabled;check.disabled=!active||busy||!id||(!pending&&!uncertain);for(const x of [item,action,name,evict,hist,profiles,remove]){x.disabled=locked||!snapshot;}
const idle=active&&!busy&&!id&&!uncertain;trialRead.disabled=!idle||!!trial||!snapshot||![3,5].includes(snapshot.diagnostic.source);trialReserve.disabled=!idle||!trial||!!trial.id||!!trial.unknown||!trial.target||equal(trial.current,trial.target);trialCommit.disabled=!idle||!trial||!trial.id||!!trial.unknown;trialCancel.disabled=trialCommit.disabled;trialCheck.disabled=!idle||!trial||!trial.unknown;trialDiscard.disabled=!idle||!trial||!!trial.id||!!trial.unknown||!equal(trial.current,trial.original);trialRestore.disabled=!idle||!trial||!!trial.id||!!trial.unknown||equal(trial.current,trial.original);trialKeep.disabled=!idle||!trial||!!trial.id||!!trial.unknown||!equal(trial.current,trial.candidate)||equal(trial.current,trial.original);
}
async function post(path,body,size){
const c=new AbortController();controller=c;const timer=setTimeout(()=>c.abort(),5000);
try{
const r=await fetch('/api/v1/'+path,{method:'POST',headers:{'Content-Type':'application/octet-stream','X-KeyCore-CSRF':csrf},body,credentials:'same-origin',mode:'same-origin',cache:'no-store',redirect:'error',referrerPolicy:'same-origin',signal:c.signal});
return await configurationReadResponse(r,size,()=>active&&!c.signal.aborted);
}finally{clearTimeout(timer);controller=null;}
}
async function run(task,failed){if(!active||busy)return;busy=true;sync();try{await task();}catch(e){if(active)failed(e);}finally{busy=false;sync();}}
function populate(data){
clearList();if(!data.diagnostic.ready){status.textContent='確定状態を取得できません。';return;}
snapshot=data;const h=data.diagnostic;hist.value=String(h.history);profiles.value=String(h.profiles);name.value='';
status.textContent='改訂 '+h.revision+' / 履歴 '+h.historyCount+'/'+h.history+' / プロファイル '+h.profileCount+'/'+h.profiles+' / 固定予約 '+h.kib+'KiB'+(data.capacity?' / 有効データ '+data.capacity.used+' / '+data.capacity.total+' B / 空き '+(data.capacity.total-data.capacity.used)+' B':' / 必要 '+need(h.history,h.profiles)+'KiB / 差 '+(h.kib-need(h.history,h.profiles))+'KiB');
action.replaceChildren();if(h.source===4||h.source===6){action.append(option(7,kinds[7]));action.value='7';}else{kinds.slice(0,7).forEach((label,i)=>action.append(option(i,label)));if(h.source===5)action.append(option(8,kinds[8]));action.value='0';}
evict.append(option(0,'削除なし'));for(const x of data.entries){list.append(el('li',describe(x)));item.append(option(x.id,describe(x)));if(removable(x)){remove.append(option(x.id,describe(x)));if(!(x.flags&1))evict.append(option(x.id,describe(x)));}}
if(data.entries.length)item.value=String(data.entries[0].id);evict.value='0';update();
}
read.onclick=()=>{if(read.disabled)return;return run(async()=>{clearList();status.textContent='読込み中。';const result=await client.refresh();if(active)populate(result);},()=>{clearList();status.textContent='取得失敗。再読込み。';});};
function packet(){
if(!snapshot||!snapshot.diagnostic.revision)throw Error('確定設定を先に保存してください。');
const h=snapshot.diagnostic,k=Number(action.value),x=snapshot.entries.find(e=>e.id===Number(item.value)),body=new Uint8Array(48),v=new DataView(body.buffer);v.setUint32(0,h.revision,true);body[4]=k;
if(k===7&&(h.source===4||h.source===6))return {body,text:'全履歴を保持して新保存形式へ移行します。物理承認が必要です。'};
if(k===8&&h.source===5)return {body,text:'全履歴に拡張設定がない場合のみ旧保存形式へ復帰します。物理承認が必要です。'};
if(![3,5].includes(h.source))throw Error('新保存形式への移行を先に実施してください。');
if(k===6){
const a=Number(hist.value),b=Number(profiles.value),ids=Array.from(remove.selectedOptions,o=>Number(o.value));
if(hist.value===''||profiles.value===''||!Number.isInteger(a)||!Number.isInteger(b)||a<0||b<1||a+b>10||(h.source===3&&need(a,b)>h.kib))throw Error('保存数・容量が不正です。');
const selected=snapshot.entries.filter(e=>ids.includes(e.id)&&removable(e));if(selected.length!==ids.length||selected.filter(e=>e.flags&1).length!==Math.max(0,h.profileCount-b)||selected.filter(e=>!(e.flags&1)).length!==Math.max(0,h.historyCount-a))throw Error('削除対象：履歴 '+Math.max(0,h.historyCount-a)+'件、プロファイル '+Math.max(0,h.profileCount-b)+'件。'+(h.source===5?'削除対象を選択してください。':'必要 '+need(h.history,h.profiles)+' → '+need(a,b)+'KiB。'));
body[5]=a;body[6]=b;body[7]=ids.length;ids.forEach((n,i)=>v.setUint32(8+i*4,n,true));return {body,text:'保存数 '+h.history+'/'+h.profiles+' → '+a+'/'+b+(h.source===5?'、'+historyCompactResizeEstimate(snapshot,a,b,ids.length)+'、本体で検査':'、必要 '+need(h.history,h.profiles)+' → '+need(a,b)+'KiB')+'、削除 '+(selected.map(describe).join(' / ')||'なし')};
}
if(!x||!Number.isInteger(k)||k<0||k>5)throw Error('対象を選択してください。');v.setUint32(8,x.id,true);let detail=kinds[k]+'：'+describe(x);
if(k===0||k===2){const bytes=new TextEncoder().encode(name.value);if(bytes.length>32||new TextDecoder('utf-8',{fatal:true,ignoreBOM:true}).decode(bytes)!==name.value||/\p{Cc}/u.test(name.value)||(k===2&&!bytes.length))throw Error('名称はUTF-8で32バイト以内。');body[5]=bytes.length;body.set(bytes,16);detail+=' → '+name.value;}
if(k===1){body[6]=(x.flags&4)?0:1;detail+=body[6]?' → 保護':' → 解除';}
if(k===2&&h.profileCount>=h.profiles)throw Error('プロファイル枠が満杯です。');
if(k===3&&(!(x.flags&1)||(x.flags&2)))throw Error('非現用プロファイルを選択してください。');
if(k===4){if((x.flags&1)||snapshot.entries.some(e=>(e.flags&2)&&(e.flags&12)))throw Error('復元できない対象です。');const e=Number(evict.value),needed=h.historyCount>=h.history||h.historyCount+h.profileCount>=h.max;if(needed){const y=snapshot.entries.find(e2=>e2.id===e&&e2.id!==x.id&&!(e2.flags&1)&&removable(e2));if(!y)throw Error('削除する別の履歴を選択してください。');v.setUint32(12,e,true);detail+=' / 削除 '+describe(y);}else if(e)throw Error('削除対象は不要です。');}
if(k===5&&!removable(x))throw Error('現用・保護・復帰必須の項目は削除不可。');
return {body,text:detail};
}
function update(){try{preview.textContent=packet().text;}catch(e){preview.textContent=e.message;}}
for(const x of [item,action,name,evict,hist,profiles,remove])x.oninput=x.onchange=update;
reserve.onclick=()=>{if(reserve.disabled)return;let p;try{p=packet();}catch(e){preview.textContent=e.message;return;}return run(async()=>{const target=await post('history-prepare',p.body,8);if(!target.some(Boolean))throw Error('Invalid target');id=target;preview.textContent=p.text;status.textContent='予約済み。30秒以内に新規物理承認し確定。';},()=>{uncertain=true;clearList();status.textContent='予約結果不明。再予約せず、設定編集に戻ってセッションを終了してください。';});};
function result(code){if(code===1){pending=true;uncertain=false;status.textContent='保存中。結果を確認してください。';return;}id=null;pending=uncertain=false;clearList();status.textContent=code===2?'保存完了。再読込み。':code===3?'変更なし。再読込み。':'未完了・結果不明 ('+code+')。再送せず本体を確認。';}
function unknown(){uncertain=true;status.textContent='通信失敗。確定を再送せず結果を確認してください。';}
commit.onclick=()=>{if(commit.disabled)return;return run(async()=>result(configurationHistoryResult(await post('history-commit',id,1))),unknown);};
check.onclick=()=>{if(check.disabled)return;return run(async()=>result(configurationHistoryResult(await post('history-status',id,1))),unknown);};
cancel.onclick=()=>{if(cancel.disabled)return;return run(async()=>{await post('history-cancel',id,0);id=null;clearList();status.textContent='取消しました。再読込み。';},unknown);};
back.onclick=()=>{if(back.disabled)return;return run(async()=>{await post('ui-close',new Uint8Array(0),0);clear();location.assign('/');},()=>{status.textContent='切替失敗。再入場してください。';});};
function equal(a,b){return !!a&&!!b&&a.length===b.length&&a.every((v,i)=>v===b[i]);}
function diff(){
trialDiff.replaceChildren();const a=configurationMap(trial.current),b=configurationMap(trial.target);
b.actions.forEach((row,i)=>{if(row.some((v,j)=>v!==a.actions[i][j]))trialDiff.append(el('li','L'+Math.floor(i/44)+' Key '+i%44+': '+a.actions[i].join('/')+' → '+row.join('/')));});
const x=configurationDance(trial.current),y=configurationDance(trial.target);if(!equal(x,y))trialDiff.append(el('li',describeDance(x,a)+' → '+describeDance(y,b)));const e=configurationExtensions(trial.current),f=configurationExtensions(trial.target);if(!equal(e,f))trialDiff.append(el('li','入力拡張: '+configurationExtensionRows(trial.current)+' → '+configurationExtensionRows(trial.target)));
}
function discardTrial(){trial=null;trialDiff.replaceChildren();}
trialRead.onclick=()=>{if(trialRead.disabled)return;return run(async()=>{
const rev=snapshot.diagnostic.revision,selected=snapshot.entries.find(e=>e.id===Number(item.value));if(!rev||!selected)throw Error('Invalid selection');
const body=new Uint8Array(8),v=new DataView(body.buffer);v.setUint32(0,rev,true);v.setUint32(4,selected.id,true);
const original=await post('configuration',new Uint8Array(0),configurationSizes),candidate=await post('history-image',body,original.length);configurationMap(original);configurationMap(candidate);
trial={original,candidate,current:original,target:candidate,id:null,unknown:false};diff();status.textContent=equal(original,candidate)?'現用RAMと同一です。':'差分を確認し、RAM操作を予約してください。Flashは変更しません。';
},()=>{discardTrial();status.textContent='候補取得失敗。再読込みしてください。';});};
trialReserve.onclick=()=>{if(trialReserve.disabled)return;return run(async()=>{const reservation=await configurationPrepare(post,trial.current,trial.target);if(!reservation.some(Boolean))throw Error('Invalid reservation');trial.id=reservation;status.textContent='RAM予約済み。30秒以内に新規物理承認。';},()=>{trial.unknown='prepare';status.textContent='RAM予約結果不明。再送せずRAM状態を確認してください。';});};
function verified(actual){configurationMap(actual);if(!equal(actual,trial.target))throw Error('Unexpected RAM');trial.current=actual;trial.id=null;trial.unknown=false;diff();status.textContent=equal(actual,trial.original)?'元のRAM設定を確認。Flashは変更していません。':'試験設定のRAM読戻し一致。Flashは変更していません。';}
function trialUnknown(){trial.unknown='commit';status.textContent='結果未確認。再送せずRAM状態を確認してください。';}
trialCommit.onclick=()=>{if(trialCommit.disabled)return;return run(async()=>{await post('configuration-commit',trial.id,0);const actual=await post('configuration',new Uint8Array(0),trial.current.length);verified(actual);},trialUnknown);};
trialCancel.onclick=()=>{if(trialCancel.disabled)return;return run(async()=>{await post('configuration-cancel',trial.id,0);trial.id=null;status.textContent='RAM予約を取消しました。';},()=>{trial.unknown='cancel';status.textContent='RAM取消結果不明。再送せずRAM状態を確認してください。';});};
trialCheck.onclick=()=>{if(trialCheck.disabled)return;return run(async()=>{const actual=await post('configuration',new Uint8Array(0),trial.current.length);if(equal(actual,trial.current)){configurationMap(actual);trial.id=null;trial.unknown=false;diff();status.textContent='現用RAMは操作前と一致しました。試験候補を保持しています。再適用する場合は明示的に新たな予約を行ってください。';return;}if(trial.unknown!=='commit'){throw Error('Unexpected RAM');}verified(actual);},()=>{status.textContent='RAM状態を確認できません。予約が残っている場合は期限後に再確認してください。再送は行いません。';});};
trialRestore.onclick=()=>{if(trialRestore.disabled)return;trial.target=trial.original;diff();status.textContent='元の設定への差分を確認してRAM操作を予約してください。';sync();};
trialDiscard.onclick=()=>{if(trialDiscard.disabled)return;discardTrial();status.textContent='試験候補を破棄しました。';sync();};
trialKeep.onclick=()=>{if(trialKeep.disabled)return;return run(async()=>{await post('ui-close',new Uint8Array(0),0);clear();location.assign('/');},()=>{status.textContent='切替失敗。再入場してください。';});};
function clear(){active=false;if(controller)controller.abort();client.invalidate();discardTrial();clearList();id=null;name.value='';status.textContent='';root.replaceChildren();sync();}
root.replaceChildren(el('h2','本体履歴・プロファイル'),read,back,status,list,label('対象',item),label('操作',action),label('名称',name),label('復元時削除',evict),label('履歴枠',hist),label('プロファイル枠',profiles),label('縮小時削除（複数選択）',remove),preview,reserve,commit,cancel,check,el('h3','RAM試験適用（Flash保存なし）'),el('p','試験中は確定履歴操作を停止します。画面を離れると元のRAM画像は失われます。再起動で確定設定へ戻ります。'),trialRead,trialDiff,trialReserve,trialCommit,trialCancel,trialCheck,trialRestore,trialDiscard,trialKeep);sync();return {clear};
}
const editor=mountHistoryEditor(document.getElementById('history'),document.querySelector('meta[name=keycore-csrf]').content);
window.addEventListener('pagehide',()=>editor.clear());
document.addEventListener('visibilitychange',()=>{if(document.hidden)editor.clear();});
</script></body></html>)HTML";
static constexpr char hash[]="4gPW89IJsJLYXc48XnO2HSGAzYfdwllwlzoh06JRfcs=";
}}
