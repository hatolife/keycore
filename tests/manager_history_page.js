'use strict';
// 生成されたHTTP応答をそのまま使い、Basicページの初期化・読取り・失効を検証する。
const assert=require('node:assert/strict');
const {readFileSync}=require('node:fs');
const {createHash}=require('node:crypto');
const vm=require('node:vm');
async function main(){
	const response=readFileSync(0,'utf8');
	const split=response.indexOf('\r\n\r\n'),headers=response.slice(0,split),body=response.slice(split+4);
	const script=body.match(/<script>([\s\S]*?)<\/script>/)[1];
	assert.ok(headers.includes("script-src 'sha256-"+createHash('sha256').update(script).digest('base64')+"'"));
	assert.ok(headers.includes('Content-Length: '+Buffer.byteLength(body)+'\r\n'));
	const node=tag=>({tag,textContent:'',children:[],disabled:false,append(...items){this.children.push(...items);},replaceChildren(...items){this.children=items;},setAttribute(){},addEventListener(type,fn){this['on'+type]=fn;}});
	const root=node('main'),read=node('button'),status=node('p'),events={},pageEvents={},requests=[];
	const token='0123456789abcdef0123456789abcdef';
	const document={hidden:false,createElement:node,getElementById:id=>({history:root,read,status})[id],querySelector:()=>({content:token}),addEventListener:(k,f)=>events[k]=f};root.ownerDocument=document;
	let delayed=false,resume,keymapCalls=0,configMode='valid',historyMode='default',navigated=null,closeCalls=0,closeStatus=403;
	function configImage(){
		const b=new Uint8Array(1952),v=new DataView(b.buffer);
		b.set([75,67,72,73,1]);v.setUint32(8,896,true);v.setUint32(12,16,true);
		for(const [offset,size,magic] of [[16,896,'KCKM'],[912,16,'KCTD']]){
			b.set(Array.from(magic,c=>c.charCodeAt(0)),offset);b[offset+4]=1;b[offset+5]=5;v.setUint16(offset+6,44,true);v.setUint32(offset+8,0x53533434,true);
			let crc=0xffffffff;for(const x of b.subarray(offset,offset+size-4)){crc^=x;for(let i=0;i<8;i++)crc=(crc>>>1)^((crc&1)?0xedb88320:0);}v.setUint32(offset+size-4,(~crc)>>>0,true);
		}
		if(configMode==='keymap-crc')b[28]^=1;
		if(configMode==='dance-crc')b[927]^=1;
		if(configMode==='padding')b[1951]=1;
		if(configMode==='size')v.setUint32(12,1041,true);
		if(configMode==='board')b[24]^=1;
		if(configMode==='reserved')b[5]=1;
		if(configMode==='truncated')return b.slice(0,-1);
		return b;
	}
	const context=vm.createContext({document,window:{addEventListener:(k,f)=>pageEvents[k]=f},location:{protocol:'http:',pathname:'/history',assign:path=>navigated=path},TextDecoder,TextEncoder,AbortController,setTimeout,clearTimeout,Uint8Array,DataView,fetch:async(path,options)=>{
		if(path==='/api/v1/ui-close'){assert.equal(options.body.length,0);assert.equal(options.headers['X-KeyCore-CSRF'],token);assert.equal(options.referrerPolicy,'same-origin');closeCalls++;return new Response(new Uint8Array(0),{status:closeStatus,headers:{'Content-Type':'application/octet-stream','Content-Length':'0'}});}
		if(path==='/api/v1/configuration'){keymapCalls++;assert.equal(options.body.length,0);assert.equal(options.headers['X-KeyCore-CSRF'],token);if(delayed){await new Promise(resolve=>resume=resolve);}return new Response(configImage(),{status:configMode==='denied'?403:200,headers:{'Content-Type':'application/octet-stream','Content-Length':'1952'}});}
		assert.equal(path,'/api/v1/history-diagnostic');assert.equal(options.headers['X-KeyCore-CSRF'],token);assert.equal(options.redirect,'error');
		const p=options.body,r=new Uint8Array(16),v=new DataView(r.buffer);requests.push(p[1]);r.set(p.slice(0,3));
		if(p[1]===20){
			const known=historyMode!=='unknown';
			r.set([known?3:0,historyMode==='full'?7:3,3,0,1,known?1:0,10,48],4);
			v.setUint32(12,historyMode==='stale'&&requests[requests.length-2]===22?8:7,true);
		}
		else{v.setUint32(4,7,true);if(p[1]===21){v.setUint32(10,1,true);r[14]=3;r[15]=3;}else if(p[9]===0){r.set([65,66,67],8);}}
		if(delayed){await new Promise(resolve=>resume=resolve);}
		return new Response(r,{status:historyMode==='conflict'&&p[1]===21?409:200,headers:{'Content-Type':'application/octet-stream','Content-Length':'16'}});
	}});
	vm.runInContext(script,context);
	assert.equal(requests.length,0);
	const [,button,info,list]=root.children[0].children,back=root.children[1];assert.equal(back.textContent,'設定編集に戻る');
	await button.onclick();assert.deepEqual(requests,[20,21,22,22,22,22,20]);assert.match(info.textContent,/固定予約 48KiB \/ 現在の上限での最小必要容量 40KiB \/ 固定予約との差 8KiB$/);assert.equal(list.children[0].textContent,'プロファイル #1 ABC [現用]');
	historyMode='full';
	await button.onclick();assert.match(info.textContent,/固定予約 48KiB \/ 現在の上限での最小必要容量 48KiB \/ 固定予約との差 0KiB$/);
	historyMode='unknown';
	await button.onclick();assert.equal(info.textContent,'確定状態を取得できません。');assert.equal(list.children.length,0);
	historyMode='full';
	await button.onclick();assert.match(info.textContent,/固定予約との差 0KiB$/);
	historyMode='stale';
	const staleStart=requests.length,staleRead=button.onclick();
	assert.equal(list.children.length,0);assert.equal(info.textContent,'読み込み中。');
	await staleRead;assert.deepEqual(requests.slice(staleStart),[20,21,22,22,22,22,20]);assert.match(info.textContent,/^確定履歴が更新されました。/);assert.doesNotMatch(info.textContent,/KiB/);assert.equal(list.children.length,0);
	historyMode='conflict';
	const conflictStart=requests.length;
	await button.onclick();assert.deepEqual(requests.slice(conflictStart),[20,21]);assert.match(info.textContent,/^確定履歴が更新されました。/);assert.equal(list.children.length,0);
	historyMode='default';
	await button.onclick();assert.match(info.textContent,/^改訂 7 /);assert.equal(list.children.length,1);
	const previousRequests=requests.length;
	await read.onclick();assert.equal(status.textContent,'SS44 / 5 layers / 44 keys / Tap Dance 0 (current RAM)');
	for(const mode of ['keymap-crc','dance-crc','padding','size','board','reserved','truncated','denied']){configMode=mode;await read.onclick();assert.match(status.textContent,/Read failed/);}
	configMode='valid';const previousCalls=keymapCalls;
	delayed=true;const keymap=read.onclick();await button.onclick();assert.equal(requests.length,previousRequests);resume();await keymap;assert.equal(keymapCalls,previousCalls+1);
	const task=button.onclick();assert.equal(read.disabled,true);await read.onclick();await back.onclick();assert.equal(closeCalls,0);assert.equal(keymapCalls,previousCalls+1);document.hidden=true;events.visibilitychange();resume();await task;
	assert.equal(root.children.length,0);assert.equal(list.children.length,0);assert.equal(info.textContent,'');assert.equal(requests.length,previousRequests+1);
	pageEvents.pagehide();assert.equal(root.children.length,0);assert.equal(read.disabled,true);await read.onclick();assert.equal(keymapCalls,previousCalls+1);
	assert.equal(navigated,null);
	document.hidden=false;delayed=false;vm.runInNewContext(script,{...context});
	const nav=root.children[1];await nav.onclick();assert.equal(closeCalls,1);assert.equal(navigated,null);assert.match(status.textContent,/切替失敗/);
	closeStatus=200;await nav.onclick();assert.equal(closeCalls,2);assert.equal(navigated,'/');assert.equal(root.children.length,0);
	console.log('Generated Manager history page PASS');
}
main().catch(e=>{console.error(e);process.exitCode=1;});
