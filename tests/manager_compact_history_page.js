'use strict';
const assert=require('node:assert/strict'),fs=require('node:fs'),vm=require('node:vm'),crypto=require('node:crypto');
async function main(){
	const generated=fs.readFileSync('keycore/include/keycore/manager_history_edit_ui_generated.hpp','utf8'),script=generated.match(/<script>([\s\S]*?)<\/script>/)[1];
	assert.ok(generated.includes('hash[]="'+crypto.createHash('sha256').update(script).digest('base64')+'"'));
	const node=tag=>({tag,textContent:'',children:[],value:'',disabled:false,selected:false,append(...items){this.children.push(...items);if(this.tag==='select'&&!this.value)this.value=this.children[0].value;},replaceChildren(...items){this.children=items;this.value='';},get selectedOptions(){return this.children.filter(x=>x.selected);}});
	const root=node('main'),token='0123456789abcdef0123456789abcdef',calls=[];
	const document={hidden:false,createElement:node,getElementById:()=>root,querySelector:()=>({content:token}),addEventListener(){}};root.ownerDocument=document;
	let source=6,revision=1,operation=0,approved=false,hasExtensions=false,excess=false,pulls=0,cancels=0,resultCode=2;
	const id=Uint8Array.of(1,0,0,0,0,0,0,0),reply=(b,status=200)=>new Response(b,{status,headers:{'Content-Type':'application/octet-stream','Content-Length':String(b.length)}});
	const estimate=vm.runInNewContext(script+'\nhistoryCompactResizeEstimate;',{document,window:{addEventListener(){}},location:{protocol:'http:'},TextDecoder,TextEncoder,AbortController,setTimeout,clearTimeout,Uint8Array,DataView,fetch:async(path,o)=>{
		const op=path.split('/').pop();calls.push(op);assert.equal(o.headers['X-KeyCore-CSRF'],token);
		if(op==='history-diagnostic'){
			const p=o.body,r=new Uint8Array(16),v=new DataView(r.buffer);r.set(p.slice(0,3));
			if(p[1]===20){r.set([source,3,3,0,1,1,10,48],4);v.setUint32(12,revision,true);}
			else{v.setUint32(4,revision,true);if(p[1]===21){r[8]=p[8];v.setUint32(10,1,true);r[14]=3;}else if(p[1]===23){assert.equal(source,5);v.setUint32(8,1008,true);v.setUint32(12,20192,true);}}
			return reply(r);
		}
		if(op==='history-prepare'){assert.equal(o.body.length,48);assert.equal(new DataView(o.body.buffer).getUint32(0,true),revision);operation=o.body[4];assert.ok(o.body.slice(5).every(x=>!x));if(operation===8&&hasExtensions)return reply(new Uint8Array(0),403);assert.ok(operation===7||operation===8);return reply(id);}
		if(op==='history-commit'){assert.deepEqual(o.body,id);if(!approved)return reply(Uint8Array.of(4));approved=false;source=operation===7?5:4;revision++;if(excess){const chunks=[Uint8Array.of(1),Uint8Array.of(2),Uint8Array.of(3)];return new Response(new ReadableStream({pull(c){pulls++;if(chunks.length)c.enqueue(chunks.shift());else c.close();},cancel(){cancels++;}},{highWaterMark:0}),{headers:{'Content-Type':'application/octet-stream','Content-Length':'1'}});}return reply(Uint8Array.of(1));}
		if(op==='history-status')return reply(Uint8Array.of(resultCode));
		throw Error(path);
	}});
	const [,read,,status,, ,al,,,,,,,reserve,commit,,check]=root.children,action=al.children[0];
	const data={capacity:{used:6120,total:20192},entries:[{},{},{}],diagnostic:{history:3,profiles:3}};
	assert.match(estimate(data,7,3,0),/6120 → 6120 \/ 20192 B、全枠最大 18704 → 31152 B/);
	assert.match(estimate(data,1,1,1),/6120 → 3008〜5144 \/ 20192 B、全枠最大 18704 → 6256 B/);
	assert.match(estimate(data,7,3,0),/容量不足の可能性/);
	await read.onclick();assert.equal(action.value,'7');assert.equal(action.children.length,1);await reserve.onclick();await commit.onclick();assert.match(status.textContent,/未完了/);assert.equal(source,6);
	await read.onclick();await reserve.onclick();approved=true;excess=true;await commit.onclick();assert.match(status.textContent,/再送せず/);assert.equal(pulls,2);assert.equal(cancels,1);assert.equal(commit.disabled,true);const before=calls.length;await commit.onclick();assert.equal(calls.length,before);excess=false;resultCode=255;await check.onclick();assert.match(status.textContent,/再送せず/);assert.equal(commit.disabled,true);assert.equal(check.disabled,false);assert.equal(reserve.disabled,true);resultCode=2;await check.onclick();await read.onclick();assert.equal(source,5);assert.match(status.textContent,/1008 \/ 20192 B/);assert.match(status.textContent,/空き 19184 B/);assert.ok(action.children.some(x=>x.value==='8'));
	action.value='8';hasExtensions=false;await reserve.onclick();approved=true;await commit.onclick();await check.onclick();await read.onclick();assert.equal(source,4);assert.equal(action.value,'7');assert.equal(action.children.length,1);
	await reserve.onclick();approved=true;await commit.onclick();await check.onclick();await read.onclick();assert.equal(source,5);
	action.value='8';hasExtensions=true;await reserve.onclick();assert.match(status.textContent,/予約結果不明/);assert.equal(source,5);assert.equal(read.disabled,true);assert.equal(reserve.disabled,true);assert.equal(commit.disabled,true);assert.equal(check.disabled,true);
	console.log('Manager compact history page PASS');
}
main().catch(e=>{console.error(e);process.exitCode=1;});
