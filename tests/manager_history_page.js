'use strict';
// 生成されたHTTP応答をそのまま使い、Basicページの初期化・読取り・失効を検証する。
const assert=require('node:assert/strict');
const {execFileSync}=require('node:child_process');
const {createHash}=require('node:crypto');
const vm=require('node:vm');
async function main(){
	const response=execFileSync(process.argv[2],['--response']).toString('utf8');
	const split=response.indexOf('\r\n\r\n'),headers=response.slice(0,split),body=response.slice(split+4);
	const script=body.match(/<script>([\s\S]*?)<\/script>/)[1];
	assert.ok(headers.includes("script-src 'sha256-"+createHash('sha256').update(script).digest('base64')+"'"));
	assert.ok(headers.includes('Content-Length: '+Buffer.byteLength(body)+'\r\n'));
	const node=tag=>({tag,textContent:'',children:[],disabled:false,append(...items){this.children.push(...items);},replaceChildren(...items){this.children=items;},setAttribute(){},addEventListener(type,fn){this['on'+type]=fn;}});
	const root=node('main'),read=node('button'),status=node('p'),events={},pageEvents={},requests=[];
	const token='0123456789abcdef0123456789abcdef';
	const document={hidden:false,createElement:node,getElementById:id=>({history:root,read,status})[id],querySelector:()=>({content:token}),addEventListener:(k,f)=>events[k]=f};root.ownerDocument=document;
	let delayed=false,resume,keymapCalls=0;
	const context=vm.createContext({document,window:{addEventListener:(k,f)=>pageEvents[k]=f},location:{protocol:'http:'},TextDecoder,TextEncoder,AbortController,setTimeout,clearTimeout,Uint8Array,DataView,fetch:async(path,options)=>{
		if(path==='/api/v1/keymap'){keymapCalls++;if(delayed){await new Promise(resolve=>resume=resolve);}return new Response(null,{status:403});}
		assert.equal(path,'/api/v1/history-diagnostic');assert.equal(options.headers['X-KeyCore-CSRF'],token);assert.equal(options.redirect,'error');
		const p=options.body,r=new Uint8Array(16),v=new DataView(r.buffer);requests.push(p[1]);r.set(p.slice(0,3));
		if(p[1]===20){r.set([3,3,3,0,1,1,10,48],4);v.setUint32(12,7,true);}
		else{v.setUint32(4,7,true);if(p[1]===21){v.setUint32(10,1,true);r[14]=3;r[15]=3;}else if(p[9]===0){r.set([65,66,67],8);}}
		if(delayed){await new Promise(resolve=>resume=resolve);}
		return new Response(r,{headers:{'Content-Type':'application/octet-stream','Content-Length':'16'}});
	}});
	vm.runInContext(script,context);
	assert.equal(requests.length,0);
	const [,button,info,list]=root.children[0].children;
	await button.onclick();assert.deepEqual(requests,[20,21,22,22,22,22,20]);assert.match(info.textContent,/40KiB/);assert.equal(list.children[0].textContent,'プロファイル #1 ABC [現用]');
	delayed=true;const keymap=read.onclick();await button.onclick();assert.equal(requests.length,7);resume();await keymap;assert.equal(keymapCalls,1);
	const task=button.onclick();assert.equal(read.disabled,true);await read.onclick();assert.equal(keymapCalls,1);document.hidden=true;events.visibilitychange();resume();await task;
	assert.equal(root.children.length,0);assert.equal(list.children.length,0);assert.equal(info.textContent,'');assert.equal(requests.length,8);
	pageEvents.pagehide();assert.equal(root.children.length,0);assert.equal(read.disabled,true);await read.onclick();assert.equal(keymapCalls,1);
	console.log('Generated Manager history page PASS');
}
main().catch(e=>{console.error(e);process.exitCode=1;});
