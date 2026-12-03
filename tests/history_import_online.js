'use strict';
const assert=require('node:assert/strict');
const fs=require('node:fs');
const html=fs.readFileSync(require('node:path').join(__dirname,'../configurator/online.html'),'utf8');
const script=html.split('<script>')[1].split('</script>')[0];
const section=(a,b)=>script.slice(script.indexOf(a),script.indexOf(b,script.indexOf(a)));
const setup=new Function(section('function crc32','function isConfig')+section('class Client','let danceCandidate')+section('function describeDance','function danceRows')+section('function decodeBulk',"$('bulkFile').onchange")+`
let session=null,transportBlocked=false;
function stopTransport(message){transportBlocked=true;return Error(message);}
return {Client,encode,crc32,decodeHistoryBulk,connect(c){session=c;transportBlocked=false;},blocked(){return transportBlocked;}};
`);
const api=setup(),board=0x53533434;
const model={board,keys:44,layers:5,actions:Array.from({length:220},()=>[0,0,0,0]),history:{ready:true,kib:48}};
function dance(usage){
 const b=new Uint8Array(48),v=new DataView(b.buffer);b.set([75,67,84,68,1,5]);v.setUint16(6,44,true);v.setUint32(8,board,true);b[16]=1;b[20]=usage;v.setUint32(44,api.crc32(b.slice(0,44)),true);return b;
}
model.dance=dance(4);
const target={...model,actions:model.actions.map((a,i)=>i===0?[9,0,0,0]:a),dance:dance(20)};
const image=new Uint8Array(1952),v=new DataView(image.buffer);image.set([75,67,72,73,1]);v.setUint32(8,896,true);v.setUint32(12,48,true);image.set(api.encode(target),16);image.set(target.dance,912);
assert.deepEqual(api.decodeHistoryBulk(image,model).actions,target.actions);
for(const offset of [0,4,5,8,12,28,924,1951]){const bad=image.slice();bad[offset]^=1;assert.throws(()=>api.decodeHistoryBulk(bad,model));}
assert.throws(()=>api.decodeHistoryBulk(image,{...model,history:null}));
assert.throws(()=>api.decodeHistoryBulk(image,{...model,board:1}));
function mock({style=0,fail=0,stale=false,mismatch=false}={}){
 const c=new api.Client({}),ops=[],staged=new Uint8Array(1952);let current=model;
 c.read=async()=>stale?target:current;c.readDance=async()=>current.dance;c.historyInfo=async()=>model.history;c.info=async()=>({allowed:true,idle:true});c.operationStyle=async()=>style;
 c.bulkRequest=async(op,arg,bytes)=>{ops.push(op);if(op===fail)throw Error('test fault');if(op===30){assert.equal(arg,board);assert.equal(new DataView(bytes.buffer).getUint32(0,true),1952);}if(op===31)staged.set(bytes,arg);if(op===32){assert.deepEqual(staged,image);current=mismatch?model:target;}};
 c.approveOperation=async(op)=>{assert.equal(op,32);ops.push(23);assert.deepEqual(staged,image);if(fail===23)throw Error('cancelled');current=target;};
 api.connect(c);return {c,ops};
}
(async()=>{
 for(const style of [0,2]){const {c,ops}=mock({style});await c.applyHistory(image,model);assert.equal(ops[0],30);assert.equal(ops.filter(x=>x===31).length,244);assert.equal(ops.at(-1),style===2?23:32);assert(!api.blocked());}
 for(const fail of [31,23]){const {c,ops}=mock({fail,style:fail===23?2:0});await assert.rejects(c.applyHistory(image,model));assert.equal(ops.at(-1),33);assert(!ops.includes(32));assert(!api.blocked());}
 for(const options of [{fail:32},{mismatch:true}]){const {c,ops}=mock(options);await assert.rejects(c.applyHistory(image,model));assert(api.blocked());assert(!ops.includes(33));}
 const {c,ops}=mock({stale:true});await assert.rejects(c.applyHistory(image,model));assert.equal(ops.length,0);
 console.log('KCHI browser codec and transfer PASS');
})().catch(e=>{console.error(e);process.exitCode=1;});
