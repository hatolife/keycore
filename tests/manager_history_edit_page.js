'use strict';
const assert=require('node:assert/strict'),fs=require('node:fs'),vm=require('node:vm'),crypto=require('node:crypto');
async function main(){
 const generated=fs.readFileSync('keycore/include/keycore/manager_history_edit_ui_generated.hpp','utf8'),script=generated.match(/<script>([\s\S]*?)<\/script>/)[1];
 assert.ok(generated.includes('hash[]="'+crypto.createHash('sha256').update(script).digest('base64')+'"'));
 const node=tag=>({tag,textContent:'',children:[],value:'',disabled:false,selected:false,append(...items){this.children.push(...items);if(this.tag==='select'&&!this.value)this.value=this.children[0].value;},replaceChildren(...items){this.children=items;this.value='';},get selectedOptions(){return this.children.filter(x=>x.selected);}});
 const root=node('main'),events={},pageEvents={},token='0123456789abcdef0123456789abcdef',requests=[];
 const document={hidden:false,createElement:node,getElementById:()=>root,querySelector:()=>({content:token}),addEventListener:(k,f)=>events[k]=f};root.ownerDocument=document;
 const rows=[{id:1,flags:3,name:'main'},{id:2,flags:0,name:'old'},{id:3,flags:4,name:'protected'}];let commitLost=false,navigation=null,result=2;
 const reply=b=>new Response(b,{status:200,headers:{'Content-Type':'application/octet-stream','Content-Length':String(b.length)}});
 vm.runInNewContext(script,{document,window:{addEventListener:(k,f)=>pageEvents[k]=f},location:{protocol:'http:',assign:p=>navigation=p},TextDecoder,TextEncoder,AbortController,setTimeout,clearTimeout,Uint8Array,DataView,fetch:async(path,o)=>{
  assert.equal(o.headers['X-KeyCore-CSRF'],token);assert.equal(o.referrerPolicy,'same-origin');assert.equal(o.redirect,'error');requests.push([path,o.body.slice()]);
  if(path.endsWith('/history-diagnostic')){const p=o.body,r=new Uint8Array(16),v=new DataView(r.buffer);r.set(p.slice(0,3));if(p[1]===20){r.set([3,3,3,2,1,1,10,48],4);v.setUint32(12,7,true);}else{v.setUint32(4,7,true);const x=rows[p[8]];if(p[1]===21){r[8]=p[8];v.setUint32(10,x.id,true);r[14]=x.flags;r[15]=x.name.length;}else if(p[9]===0){r.set(new TextEncoder().encode(x.name).slice(0,8),8);}else if(p[9]===1){r.set(new TextEncoder().encode(x.name).slice(8),8);}}return reply(r);}
  if(path.endsWith('/history-prepare')){assert.equal(o.body.length,48);assert.equal(new DataView(o.body.buffer).getUint32(0,true),7);return reply(Uint8Array.of(1,2,3,4,5,6,7,8));}
  if(path.endsWith('/history-commit')){if(commitLost)throw Error('lost');return reply(Uint8Array.of(1));}
  if(path.endsWith('/history-status'))return reply(Uint8Array.of(result));
  if(path.endsWith('/history-cancel')||path.endsWith('/ui-close'))return reply(new Uint8Array(0));
  throw Error(path);
 }});
 const [,read,back,status,list,il,al,nl,el,hl,pl,rl,preview,reserve,commit,cancel,check]=root.children;
 const [item,action,name,evict,hist,profiles,remove]=[il,al,nl,el,hl,pl,rl].map(x=>x.children[0]);
 assert.equal(reserve.disabled,true);await read.onclick();assert.equal(list.children.length,3);assert.match(status.textContent,/改訂 7/);
 action.value='5';item.value='3';let n=requests.length;await reserve.onclick();assert.equal(requests.length,n);assert.match(preview.textContent,/削除不可/);
 action.value='6';hist.value='1';profiles.value='3';await reserve.onclick();assert.equal(requests.length,n);assert.match(preview.textContent,/履歴 1件/);remove.children[0].selected=true;await reserve.onclick();assert.equal(back.disabled,true);assert.equal(commit.disabled,false);let packet=requests.at(-1)[1];assert.deepEqual(Array.from(packet.slice(4,12)),[6,1,3,1,2,0,0,0]);await cancel.onclick();assert.match(status.textContent,/取消/);
 await read.onclick();action.value='0';item.value='1';name.value='新名称';await reserve.onclick();packet=requests.at(-1)[1];assert.equal(packet[4],0);assert.equal(packet[5],9);commitLost=true;await commit.onclick();assert.equal(commit.disabled,true);assert.equal(check.disabled,false);assert.equal(back.disabled,true);n=requests.length;await commit.onclick();assert.equal(requests.length,n);await check.onclick();assert.match(status.textContent,/保存完了/);assert.equal(list.children.length,0);
 await read.onclick();action.value='2';item.value='2';name.value='copy';await reserve.onclick();commitLost=false;await commit.onclick();assert.equal(check.disabled,false);result=1;await check.onclick();assert.equal(check.disabled,false);result=2;await check.onclick();assert.match(status.textContent,/保存完了/);await back.onclick();assert.equal(navigation,'/');assert.equal(root.children.length,0);pageEvents.pagehide();assert.equal(root.children.length,0);
 console.log('Generated history editor PASS');
}
main().catch(e=>{console.error(e);process.exitCode=1;});
