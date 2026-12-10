'use strict';
const assert=require('node:assert/strict'),fs=require('node:fs'),vm=require('node:vm'),crypto=require('node:crypto');
async function main(failure){
 const generated=fs.readFileSync('keycore/include/keycore/manager_history_edit_ui_generated.hpp','utf8'),script=generated.match(/<script>([\s\S]*?)<\/script>/)[1];
 assert.ok(generated.includes('hash[]="'+crypto.createHash('sha256').update(script).digest('base64')+'"'));
 const node=tag=>({tag,textContent:'',children:[],value:'',disabled:false,selected:false,append(...items){this.children.push(...items);if(this.tag==='select'&&!this.value)this.value=this.children[0].value;},replaceChildren(...items){this.children=items;this.value='';},get selectedOptions(){return this.children.filter(x=>x.selected);}});
 const root=node('main'),events={},pageEvents={},token='0123456789abcdef0123456789abcdef',requests=[];
 const document={hidden:false,createElement:node,getElementById:()=>root,querySelector:()=>({content:token}),addEventListener:(k,f)=>events[k]=f};root.ownerDocument=document;
 function image(usage){
  const b=new Uint8Array(1952),v=new DataView(b.buffer);b.set([75,67,72,73,1]);v.setUint32(8,896,true);v.setUint32(12,16,true);b[28]=usage;
  for(const [offset,size,magic] of [[16,896,'KCKM'],[912,16,'KCTD']]){b.set(Array.from(magic,c=>c.charCodeAt(0)),offset);b[offset+4]=1;b[offset+5]=5;v.setUint16(offset+6,44,true);v.setUint32(offset+8,0x53533434,true);let crc=0xffffffff;for(const x of b.subarray(offset,offset+size-4)){crc^=x;for(let i=0;i<8;i++)crc=(crc>>>1)^((crc&1)?0xedb88320:0);}v.setUint32(offset+size-4,(~crc)>>>0,true);}return b;
 }
 let current=image(4),candidate=image(5),ramPending=null,approved=false,lostRam=false,lostPrepare=false,lostCancel=false,rejectCommit=false;
 const rows=[{id:1,flags:3,name:'main'},{id:2,flags:0,name:'old'},{id:3,flags:4,name:'protected'}];let commitLost=false,navigation=null,result=2,prepareLost=false,closeLost=false;
 let imageStreamMode="",pulls=0,cancels=0;
 const reply=b=>new Response(b,{status:200,headers:{'Content-Type':'application/octet-stream','Content-Length':String(b.length)}});
 vm.runInNewContext(script,{document,window:{addEventListener:(k,f)=>pageEvents[k]=f},location:{protocol:'http:',assign:p=>navigation=p},TextDecoder,TextEncoder,AbortController,setTimeout,clearTimeout,Uint8Array,DataView,fetch:async(path,o)=>{
  assert.equal(o.headers['X-KeyCore-CSRF'],token);assert.equal(o.referrerPolicy,'same-origin');assert.equal(o.redirect,'error');requests.push([path,o.body.slice()]);
  if(path.endsWith('/history-diagnostic')){const p=o.body,r=new Uint8Array(16),v=new DataView(r.buffer);r.set(p.slice(0,3));if(p[1]===20){r.set([3,3,3,2,1,1,10,48],4);v.setUint32(12,7,true);}else{v.setUint32(4,7,true);const x=rows[p[8]];if(p[1]===21){r[8]=p[8];v.setUint32(10,x.id,true);r[14]=x.flags;r[15]=x.name.length;}else if(p[9]===0){r.set(new TextEncoder().encode(x.name).slice(0,8),8);}else if(p[9]===1){r.set(new TextEncoder().encode(x.name).slice(8),8);}}return reply(r);}
  if(path.endsWith('/configuration'))return ramPending?new Response(null,{status:503}):reply(current.slice());
  if(path.endsWith('/history-image')){const v=new DataView(o.body.buffer);assert.equal(v.getUint32(0,true),7);assert.equal(v.getUint32(4,true),2);if(imageStreamMode){
   const chunks=imageStreamMode==='long'?[candidate.slice(),Uint8Array.of(1),Uint8Array.of(2)]:[candidate.slice(0,-1)];
   return new Response(new ReadableStream({pull(c){pulls++;if(chunks.length)c.enqueue(chunks.shift());else c.close();},cancel(){cancels++;}},{highWaterMark:0}),{headers:{'Content-Type':'application/octet-stream','Content-Length':String(candidate.length)}});
  }return reply(candidate.slice());}
  if(path.endsWith('/configuration-prepare-edit')){assert.deepEqual(o.body.slice(0,1952),current);ramPending=o.body.slice(1952);if(lostPrepare)throw Error('lost prepare');return reply(Uint8Array.of(1,2,3,4,5,6,7,8));}
  if(path.endsWith('/configuration-commit')){assert(approved);approved=false;if(rejectCommit)throw Error('lost commit before apply');current=ramPending;ramPending=null;if(lostRam)throw Error('lost RAM');return reply(new Uint8Array(0));}
  if(path.endsWith('/configuration-cancel')){if(lostCancel)throw Error('lost cancel');ramPending=null;return reply(new Uint8Array(0));}
  if(path.endsWith('/history-prepare')){if(prepareLost)throw Error('lost reservation');assert.equal(o.body.length,48);assert.equal(new DataView(o.body.buffer).getUint32(0,true),7);return reply(Uint8Array.of(1,2,3,4,5,6,7,8));}
  if(path.endsWith('/history-commit')){if(commitLost)throw Error('lost');return reply(Uint8Array.of(1));}
  if(path.endsWith('/history-status'))return reply(Uint8Array.of(result));
  if(path.endsWith('/ui-close')&&closeLost)throw Error('lost close');
  if(path.endsWith('/ui-close'))ramPending=null;
  if(path.endsWith('/history-cancel')||path.endsWith('/ui-close'))return reply(new Uint8Array(0));
  throw Error(path);
 }});
 const [,read,back,status,list,il,al,nl,el,hl,pl,rl,preview,reserve,commit,cancel,check]=root.children;
 const [item,action,name,evict,hist,profiles,remove]=[il,al,nl,el,hl,pl,rl].map(x=>x.children[0]);
 assert.equal(reserve.disabled,true);await read.onclick();assert.equal(list.children.length,3);assert.match(status.textContent,/改訂 7/);
 action.value='5';item.value='3';let n=requests.length;await reserve.onclick();assert.equal(requests.length,n);assert.match(preview.textContent,/削除不可/);
 action.value='6';hist.value='1';profiles.value='3';await reserve.onclick();assert.equal(requests.length,n);assert.match(preview.textContent,/履歴 1件/);remove.children[0].selected=true;await reserve.onclick();assert.equal(back.disabled,true);assert.equal(commit.disabled,false);let packet=requests.at(-1)[1];assert.deepEqual(Array.from(packet.slice(4,12)),[6,1,3,1,2,0,0,0]);await cancel.onclick();assert.match(status.textContent,/取消/);
 await read.onclick();action.value='0';item.value='1';name.value='新名称';await reserve.onclick();packet=requests.at(-1)[1];assert.equal(packet[4],0);assert.equal(packet[5],9);commitLost=true;await commit.onclick();assert.equal(commit.disabled,true);assert.equal(check.disabled,false);assert.equal(back.disabled,true);n=requests.length;await commit.onclick();assert.equal(requests.length,n);for(const malformed of [0,255]){result=malformed;await check.onclick();assert.match(status.textContent,/確定を再送せず/);assert.equal(check.disabled,false);assert.equal(commit.disabled,true);assert.equal(cancel.disabled,true);assert.equal(reserve.disabled,true);}result=2;await check.onclick();assert.match(status.textContent,/保存完了/);assert.equal(list.children.length,0);
 await read.onclick();action.value='2';item.value='2';name.value='copy';await reserve.onclick();commitLost=false;await commit.onclick();assert.equal(check.disabled,false);result=1;await check.onclick();assert.equal(check.disabled,false);result=2;await check.onclick();assert.match(status.textContent,/保存完了/);await read.onclick();item.value='2';const [, ,trialRead,trialDiff,trialReserve,trialCommit,trialCancel,trialCheck,trialRestore,trialDiscard,trialKeep]=root.children.slice(17);
 imageStreamMode='long';await trialRead.onclick();assert.match(status.textContent,/候補取得失敗/);assert.equal(pulls,2);assert.equal(cancels,1);assert.equal(trialReserve.disabled,true);
 imageStreamMode='short';await trialRead.onclick();assert.match(status.textContent,/候補取得失敗/);assert.equal(trialReserve.disabled,true);
 imageStreamMode='';assert.equal(trialRead.disabled,false);await trialRead.onclick();assert.equal(trialDiff.children.length,1);assert.match(trialDiff.children[0].textContent,/4\/0\/0\/0 → 5/);assert.equal(reserve.disabled,true);assert.equal(back.disabled,true);assert.equal(trialKeep.disabled,true);await trialReserve.onclick();assert.equal(trialDiscard.disabled,true);await trialCancel.onclick();assert.equal(ramPending,null);await trialReserve.onclick();approved=true;lostRam=true;await trialCommit.onclick();assert.equal(current[28],5);assert.equal(trialCommit.disabled,true);n=requests.length;await trialCommit.onclick();assert.equal(requests.length,n);await trialCheck.onclick();assert.match(status.textContent,/試験設定のRAM読戻し一致/);assert.equal(trialKeep.disabled,false);trialRestore.onclick();assert.equal(trialDiff.children.length,1);await trialReserve.onclick();approved=true;lostRam=false;await trialCommit.onclick();assert.equal(current[28],4);assert.match(status.textContent,/元のRAM設定/);trialDiscard.onclick();assert.equal(back.disabled,false);
 if(failure!=='history'){
  item.value='2';await trialRead.onclick();lostPrepare=['prepare','retry-prepare'].includes(failure);await trialReserve.onclick();
  if(['cancel','retry-cancel'].includes(failure)){lostCancel=true;await trialCancel.onclick();}
  if(failure==='commit'||failure==='retry'){approved=true;rejectCommit=true;await trialCommit.onclick();}await trialCheck.onclick();assert.match(status.textContent,/予約が残っている場合は期限後/);
  assert.ok(ramPending);assert.equal(trialReserve.disabled,true);assert.equal(trialCommit.disabled,true);assert.equal(trialDiscard.disabled,true);assert.equal(trialCheck.disabled,false);assert.equal(back.disabled,false);
  n=requests.length;await trialReserve.onclick();await trialCommit.onclick();assert.equal(requests.length,n);
  if(failure.startsWith('retry')){ramPending=null;lostPrepare=lostCancel=false;current=image(failure==='retry'?6:5);await trialCheck.onclick();assert.equal(trialReserve.disabled,true);assert.equal(trialCheck.disabled,false);current=image(4);n=requests.length;await trialCheck.onclick();assert.equal(requests.length,n+1);assert.match(status.textContent,/操作前と一致/);assert.equal(trialReserve.disabled,false);assert.equal(trialCommit.disabled,true);assert.equal(trialCheck.disabled,true);assert.equal(trialDiff.children.length,1);await trialReserve.onclick();assert.equal(trialCommit.disabled,false);assert.ok(ramPending);await trialCancel.onclick();trialDiscard.onclick();assert.equal(current[28],4);}await back.onclick();assert.equal(navigation,'/');assert.equal(ramPending,null);assert.equal(root.children.length,0);return;
 }
 await read.onclick();action.value='0';item.value='1';name.value='lost';prepareLost=true;await reserve.onclick();assert.match(status.textContent,/予約結果不明/);assert.equal(read.disabled,true);assert.equal(reserve.disabled,true);assert.equal(trialRead.disabled,true);assert.equal(check.disabled,true);assert.equal(back.disabled,false);n=requests.length;await read.onclick();await reserve.onclick();await trialRead.onclick();assert.equal(requests.length,n);closeLost=true;await back.onclick();assert.equal(navigation,null);assert.equal(reserve.disabled,true);assert.equal(read.disabled,true);closeLost=false;
 await back.onclick();assert.equal(navigation,'/');assert.equal(root.children.length,0);pageEvents.pagehide();assert.equal(root.children.length,0);
 console.log('Generated history editor PASS');
}
(async()=>{for(const failure of ['history','prepare','cancel','commit','retry','retry-prepare','retry-cancel'])await main(failure);})().catch(e=>{console.error(e);process.exitCode=1;});
