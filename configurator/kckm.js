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
