// KCTDの正規形と全アクションを検査して、保存対象の実データを明示する。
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
