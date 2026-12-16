'use strict';
const assert=require('node:assert/strict');
const {decodeHistoryRestorePreview,createHistoryRestoreHttpRequest,createHistoryRestoreClient}=require('../configurator/manager-history-restore.js');
function preview(destination=0){
	const before=[[1,3,'現用'],[2,4,'保護'],[3,0,'旧履歴']],after=destination?[[1,3,'現用'],[2,4,'保護'],[3,0,'復元']]:[...before,[8,0,'復元']];
	const data=new Uint8Array(32+40*(before.length+after.length)),v=new DataView(data.buffer);data.set([75,67,82,80,1,before.length,after.length,0]);v.setBigUint64(8,19n,true);v.setUint32(16,7,true);v.setUint32(20,3000,true);v.setUint32(24,4000,true);data.set([3,3,3,3],28);
	let offset=32;for(const [id,flags,name] of [...before,...after]){const b=new TextEncoder().encode(name);v.setUint32(offset,id,true);data[offset+4]=flags;data[offset+5]=b.length;data.set(b,offset+8);offset+=40;}return data;
}
function testPreview(){
	const a=decodeHistoryRestorePreview(preview(),7,0),b=decodeHistoryRestorePreview(preview(3),7,3);assert.equal(a.id,19n);assert.equal(a.after[3].id,8);assert.equal(b.after[2].name,'復元');assert(Object.isFrozen(a.after[0]));
	for(const [offset,value] of [[0,0],[4,2],[5,0],[7,1],[8,0],[16,8],[20,0],[30,2],[32,0],[36,2],[37,33],[38,1],[39,1],[40,0xff],[71,1],[72,1],[152,9],[156,7],[272,9],[276,2]]){
		const bad=preview();bad[offset]=value;if(offset===20){bad.fill(0,20,24);}assert.throws(()=>decodeHistoryRestorePreview(bad,7,0),undefined,`offset ${offset}`);
	}
	assert.throws(()=>decodeHistoryRestorePreview(preview().subarray(0,-1),7,0));assert.throws(()=>decodeHistoryRestorePreview(preview(),8,0));assert.throws(()=>decodeHistoryRestorePreview(preview(3),7,2));assert.throws(()=>decodeHistoryRestorePreview(preview(),7,3));
}
function fixture(destination=0){
	let mode='',auth=true,resolve;const calls=[],buffers=[];
	const request=async(op,body)=>{calls.push(op);buffers.push(body);const v=new DataView(body.buffer,body.byteOffset,body.byteLength);
		if(op==='prepare'){assert.equal(v.getUint32(0,true),7);assert.equal(v.getUint32(4,true),destination);assert.deepEqual([...body.slice(8)],[0xc3,1,42]);if(mode==='delay')await new Promise(r=>resolve=r);if(mode==='bad-preview'){const b=preview();b[7]=1;return b;}return preview(destination);}
		assert.equal(v.getBigUint64(0,true),19n);if(op===mode)throw Error('Lost response');
		if(op==='auth-begin')return Uint8Array.of(5,0,0,0);if(op==='cancel')return new Uint8Array(0);return Uint8Array.of(op==='commit'?1:mode==='uncertain'?10:2);
	};
	let aborted=false;request.abort=()=>{aborted=true;};const client=createHistoryRestoreClient(request,async attempt=>{assert.equal(attempt,5);return auth;});
	return {client,calls,buffers,set mode(v){mode=v;},set auth(v){auth=v;},get resolve(){return resolve;},get aborted(){return aborted;}};
}
async function testWholeClient(){
	const source=new Uint8Array(20272);source.set([128,75,82,84,1,1,1,0]);
	const whole=()=>{const b=preview();b[4]=2;return b;};
	assert.throws(()=>decodeHistoryRestorePreview(whole(),7,0));
	assert.throws(()=>decodeHistoryRestorePreview(preview(),7,0,true));
	assert.throws(()=>decodeHistoryRestorePreview(whole(),7,2,true));
	for(const [offset,value] of [[36,7],[31,0],[156,7],[276,2],[272,9]]){
		const b=whole();b[offset]=value;assert.throws(()=>decodeHistoryRestorePreview(b,7,0,true));
	}
	const limits=whole();limits[30]=5;
	assert.equal(decodeHistoryRestorePreview(limits,7,0,true).afterHistory,5);
	for(const bad of [0,1,2,3]){
		const sent=[],received=[];
		const client=createHistoryRestoreClient(async(op,body)=>{
			const number=sent.length+1,view=new DataView(body.buffer);sent.push(body);
			assert.equal(op,'whole');assert.equal(view.getUint32(0,true),7);assert.equal(view.getUint32(4,true),(number-1)*8192);
			assert.equal(body.length,number===3?3896:8200);
			const reply=bad===number?Uint8Array.of(9):number===3?whole():Uint8Array.of(number);
			received.push(reply);return reply;
		},async()=>true);
		await assert.rejects(client.prepareWhole(7,source.slice(0,-1)));
		if(bad){await assert.rejects(client.prepareWhole(7,source));assert.equal(client.state(),'retired');assert.equal(sent.length,bad);}
		else{const result=await client.prepareWhole(7,source);assert.equal(result.whole,true);assert.equal(client.state(),'reserved');}
		assert.ok([...sent,...received].every(b=>b.every(x=>!x)));
	}
}
async function testClient(){
	const cipher=Uint8Array.of(0xc3,1,42);let f=fixture(),c=f.client;
	await assert.rejects(c.prepare(7,0,Uint8Array.of(75,67,69)));assert.equal(f.calls.length,0);
	let v=await c.prepare(7,0,cipher);assert.equal(c.state(),'reserved');await assert.rejects(c.commit(v,true));await assert.rejects(c.authenticate({...v}));assert(await c.authenticate(v));await assert.rejects(c.commit(v,false));assert.equal(await c.commit(v,true),1);assert.equal(c.state(),'pending');await assert.rejects(c.commit(v,true));await assert.rejects(c.cancel());assert.equal(await c.status(),2);assert.equal(c.state(),'idle');assert.deepEqual(f.calls,['prepare','auth-begin','commit','status']);assert(f.buffers.every(b=>b.every(x=>!x)));assert.deepEqual([...cipher],[0xc3,1,42]);
	f=fixture();c=f.client;v=await c.prepare(7,0,cipher);f.auth=false;assert.equal(await c.authenticate(v),false);assert.equal(c.state(),'cancelOnly');await assert.rejects(c.authenticate(v));await assert.rejects(c.commit(v,true));await c.cancel();assert.equal(c.state(),'idle');
	f=fixture();c=f.client;v=await c.prepare(7,0,cipher);f.mode='auth-begin';await assert.rejects(c.authenticate(v));assert.equal(c.state(),'cancelOnly');f.mode='cancel';await assert.rejects(c.cancel());assert.equal(c.state(),'uncertain');await assert.rejects(c.cancel());f.mode='';assert.equal(await c.status(),2);
	f=fixture();c=f.client;v=await c.prepare(7,0,cipher);assert(await c.authenticate(v));f.mode='commit';await assert.rejects(c.commit(v,true));assert.equal(c.state(),'uncertain');await assert.rejects(c.commit(v,true));f.mode='status';await assert.rejects(c.status());assert.equal(c.state(),'uncertain');f.mode='uncertain';assert.equal(await c.status(),10);assert.equal(c.state(),'retired');await assert.rejects(c.prepare(7,0,cipher));assert.equal(f.calls.filter(x=>x==='commit').length,1);
	f=fixture();c=f.client;f.mode='bad-preview';await assert.rejects(c.prepare(7,0,cipher));assert.equal(c.state(),'retired');await assert.rejects(c.prepare(7,0,cipher));
	f=fixture();c=f.client;f.mode='delay';const task=c.prepare(7,0,cipher);await assert.rejects(c.prepare(7,0,cipher));c.invalidate();assert(f.aborted);f.resolve();await assert.rejects(task);assert.equal(c.state(),'retired');assert(f.buffers[0].every(x=>!x));
}
async function testHttp(){
	const csrf='0123456789abcdef0123456789abcdef';Object.defineProperty(globalThis,'location',{configurable:true,value:{protocol:'http:'}});Object.defineProperty(globalThis,'isSecureContext',{configurable:true,value:false,writable:true});assert.throws(()=>createHistoryRestoreHttpRequest(csrf));globalThis.location.protocol='https:';assert.throws(()=>createHistoryRestoreHttpRequest(csrf));globalThis.isSecureContext=true;assert.throws(()=>createHistoryRestoreHttpRequest('bad'));
	const request=createHistoryRestoreHttpRequest(csrf);let mode='',calls=0;globalThis.fetch=async(path,o)=>{++calls;assert.equal(path,'/api/v1/history-restore-status');assert.equal(o.method,'POST');assert.equal(o.mode,'same-origin');assert.equal(o.redirect,'error');assert.equal(o.cache,'no-store');assert.equal(o.referrerPolicy,'same-origin');assert.equal(o.headers['X-KeyCore-CSRF'],csrf);return new Response(Uint8Array.of(2),{status:mode==='denied'?403:200,headers:{'Content-Type':'application/octet-stream','Content-Length':mode==='length'?'2':'1'}});};
	let body=new Uint8Array(8).fill(1);assert.deepEqual(await request('status',body),Uint8Array.of(2));assert(body.every(x=>!x));for(const m of ['denied','length']){mode=m;body=new Uint8Array(8).fill(1);await assert.rejects(request('status',body));assert(body.every(x=>!x));}await assert.rejects(request('other',new Uint8Array(8)));assert.equal(calls,3);
}
async function testHttpStream(){
	const request=createHistoryRestoreHttpRequest('0123456789abcdef0123456789abcdef');
	let mode='',cancelled=0,signal;
	globalThis.fetch=async(path,o)=>{
		signal=o.signal;let chunks=0;const headers={'Content-Type':'application/octet-stream','Content-Length':mode==='empty'?'0':'1'};
		if(mode==='header')headers['Content-Type']='text/plain';
		return new Response(new ReadableStream({
			pull(c){
				if(mode==='header'||mode==='overflow'){c.enqueue(Uint8Array.of(2,3));return;}
				if(mode==='truncated'){c.close();return;}
				if(mode==='abort'){if(!chunks++){c.enqueue(Uint8Array.of(2));}else{request.abort();c.close();}return;}
				if(mode==='empty'){c.close();return;}
				if(!chunks++){c.enqueue(Uint8Array.of(2));}else c.close();
			},cancel(){++cancelled;}
		}),{headers});
	};
	for(const m of ['header','overflow','truncated','abort']){
		mode=m;const body=new Uint8Array(8).fill(1);const before=cancelled;
		await assert.rejects(request('status',body));assert(body.every(x=>!x));assert(signal.aborted);
		if(m==='header'||m==='overflow')assert.equal(cancelled,before+1);
	}
	mode='';assert.deepEqual(await request('status',new Uint8Array(8)),Uint8Array.of(2));assert(!signal.aborted);
	mode='empty';assert.deepEqual(await request('cancel',new Uint8Array(8)),new Uint8Array(0));
	// 予約応答も分割受信でき、宣言長と実長の一致を検査する。
	const data=preview();globalThis.fetch=async()=>new Response(new ReadableStream({start(c){c.enqueue(data.slice(0,17));c.enqueue(data.slice(17));c.close();}}),{headers:{'Content-Type':'application/octet-stream','Content-Length':String(data.length)}});
	assert.deepEqual(await request('prepare',new Uint8Array(9)),data);
}
async function testRestoreUi(){
	const {mountHistoryRestore}=require('../configurator/manager-history-restore.js');
	const rows=[{id:1,flags:3,name:'現用'},{id:2,flags:4,name:'保護'},{id:3,flags:0,name:'旧履歴'}];
	function mount(f,entries=rows,transfer){
		const node=tag=>({tag,textContent:'',value:'',children:[],checked:false,disabled:false,append(...items){this.children.push(...items);},replaceChildren(...items){this.children=items;},setAttribute(k,v){this[k]=v;}});
		const root=node('main');root.ownerDocument={createElement:node};const buffers=[];
		const ui=mountHistoryRestore(root,f.client,7,entries,transfer||((revision,id)=>{assert.equal(revision,7);assert.equal(id,0);const b=Uint8Array.of(0xc3,1,42);buffers.push(b);return b;}));
		const [,,label,prepare,status,diff,confirmation,auth,commit,cancel,check]=root.children;
		const destination=label.children[0],confirm=confirmation.children[0];
		return {root,ui,destination,prepare,status,diff,confirm,auth,commit,cancel,check,buffers};
	}
	let f=fixture(),u=mount(f);
	assert.deepEqual(u.destination.children.map(x=>x.value),['','0','3']);assert(u.prepare.disabled);assert(u.auth.disabled);assert(u.commit.disabled);u.destination.value='2';u.destination.onchange();assert(u.prepare.disabled);await u.prepare.onclick();assert.equal(f.calls.length,0);
	u.destination.value='0';u.destination.onchange();await u.prepare.onclick();assert(u.destination.disabled);assert(u.auth.disabled);assert(u.cancel.disabled===false);assert(u.buffers.every(b=>b.every(x=>!x)));assert.match(u.diff.children[0].textContent,/3000 → 4000 B/);assert.match(u.diff.children.at(-1).textContent,/追加：.*#8 復元/);
	u.confirm.checked=true;u.confirm.onchange();assert(!u.auth.disabled);await u.auth.onclick();assert.match(u.status.textContent,/新しい物理承認/);assert(!u.commit.disabled);f.mode='commit';await u.commit.onclick();assert(u.commit.disabled);assert(!u.check.disabled);await u.commit.onclick();assert.equal(f.calls.filter(x=>x==='commit').length,1);f.mode='';await u.check.onclick();assert.match(u.status.textContent,/保存完了/);assert(u.prepare.disabled);assert(u.check.disabled);assert.equal(u.diff.children.length,0);
	f=fixture(3);u=mount(f,rows,(revision,id)=>{assert.equal(revision,7);assert.equal(id,3);return Uint8Array.of(0xc3,1,42);});u.destination.value='3';u.destination.onchange();await u.prepare.onclick();assert.match(u.diff.children.at(-1).textContent,/上書き：.*旧履歴.*復元/);u.confirm.checked=true;u.confirm.onchange();await u.auth.onclick();await u.commit.onclick();assert.match(u.status.textContent,/保存中/);assert(u.commit.disabled);assert(!u.check.disabled);await u.check.onclick();assert.match(u.status.textContent,/保存完了/);
	f=fixture();u=mount(f,rows.map(x=>x.id===3?{...x,name:'古い一覧'}:x));u.destination.value='0';u.destination.onchange();await u.prepare.onclick();assert.match(u.status.textContent,/一致しません/);assert(u.auth.disabled);assert(u.commit.disabled);assert(!u.cancel.disabled);await u.cancel.onclick();assert.match(u.status.textContent,/取消/);
	f=fixture();u=mount(f);u.destination.value='0';u.destination.onchange();await u.prepare.onclick();f.auth=false;u.confirm.checked=true;u.confirm.onchange();await u.auth.onclick();assert(u.commit.disabled);assert(!u.cancel.disabled);await u.cancel.onclick();assert(u.prepare.disabled);
	// 外側が画面部品や旧イベントを保持しても、終了後に一覧や差分を再利用できない。
	f=fixture();u=mount(f);u.destination.value='0';u.destination.onchange();await u.prepare.onclick();u.confirm.checked=true;u.confirm.onchange();await u.auth.onclick();const staleCommit=u.commit.onclick;assert(u.diff.children.length>0);u.ui.clear();assert.equal(u.diff.children.length,0);assert.equal(u.destination.children.length,0);assert.equal(u.destination.value,'');assert.equal(u.confirm.checked,false);assert.equal(u.status.textContent,'');assert.equal(u.commit.onclick,null);assert.equal(u.destination.onchange,null);assert(u.commit.disabled);await staleCommit();assert.deepEqual(f.calls,['prepare','auth-begin']);assert(f.aborted);u.ui.clear();
	f=fixture();let release;const cipher=Uint8Array.of(0xc3,1,42);u=mount(f,rows,()=>new Promise(r=>release=r));u.destination.value='0';u.destination.onchange();const work=u.prepare.onclick();u.ui.clear();release(cipher);await work;assert(cipher.every(x=>!x));assert.equal(f.calls.length,0);assert.equal(u.root.children.length,0);assert.equal(u.diff.children.length,0);assert.equal(u.destination.children.length,0);assert(f.aborted);
	f=fixture();u=mount(f);u.destination.value='0';u.destination.onchange();f.mode='delay';const pending=u.prepare.onclick();await Promise.resolve();u.ui.clear();f.resolve();await pending;assert(u.buffers.every(b=>b.every(x=>!x)));assert.equal(u.root.children.length,0);
}
async function testOwnerRestore(){
	const fs=require('node:fs'),vm=require('node:vm');
	const {mountHistoryRestore}=require('../configurator/manager-history-restore.js');
	const node=tag=>({tag,textContent:'',value:'',children:[],checked:false,disabled:false,append(...items){this.children.push(...items);},replaceChildren(...items){this.children=items;},setAttribute(k,v){this[k]=v;}});
	const root=node('main'),restoreRoot=node('section');root.ownerDocument=restoreRoot.ownerDocument={createElement:node};
	const calls=[],beforeOperations=[],panels=[];const context={window:{isSecureContext:true},location:{protocol:'https:'},Uint8Array,TextEncoder,AbortController,setTimeout,clearTimeout,fetch:async(path,o)=>{calls.push(path);const reply=path.endsWith('owner-login-begin')?Uint8Array.of(1,0,0,0):new Uint8Array(0);return new Response(reply,{headers:{'Content-Type':'application/octet-stream','Content-Length':String(reply.length)}});}};
	const mountOwner=vm.runInNewContext(fs.readFileSync('configurator/manager-owner.js','utf8')+'\nmountOwner;',context);
	const options={beforeOperation:i=>beforeOperations.push(i),openHistoryRestore:close=>{
		const f=fixture(),ui=mountHistoryRestore(restoreRoot,f.client,7,[{id:1,flags:3,name:'現用'},{id:2,flags:4,name:'保護'},{id:3,flags:0,name:'旧履歴'}],()=>Uint8Array.of(0xc3,1,42),close);
		const panel={f,ui,close,button:restoreRoot.children.at(-1)};panels.push(panel);return ui;
	}};
	const csrf='0123456789abcdef0123456789abcdef';
	const owner=mountOwner(root,csrf,options),password=root.children[2],buttons=root.children.slice(6,-1),open=buttons.at(-1);
	assert.equal(open.textContent,'履歴の復元へ');assert(open.disabled);await open.onclick();assert.equal(panels.length,0);
	password.value='test passphrase';await buttons[6].onclick();assert(!open.disabled);await open.onclick();assert(buttons.every(b=>b.disabled));
	const first=panels[0];assert.equal(first.button.textContent,'復元画面を終了');assert(!first.button.disabled);first.button.onclick();assert.equal(restoreRoot.children.length,0);assert(first.f.aborted);assert(!open.disabled);
	await open.onclick();first.close();assert(buttons.every(b=>b.disabled));const second=panels[1];
	const [,,label,prepare,,,,,,cancel]=restoreRoot.children;const destination=label.children[0];destination.value='0';destination.onchange();await prepare.onclick();assert(second.button.disabled);second.button.onclick();assert(buttons.every(b=>b.disabled));assert.equal(second.f.client.state(),'reserved');await cancel.onclick();assert(!second.button.disabled);second.button.onclick();assert(!open.disabled);assert.equal(restoreRoot.children.length,0);
	await open.onclick();const third=panels[2];third.f.mode='bad-preview';const [,,label3,prepare3]=restoreRoot.children;label3.children[0].value='0';label3.children[0].onchange();await prepare3.onclick();assert(third.button.disabled);third.button.onclick();assert(buttons.every(b=>b.disabled));
	owner.clear();assert(third.f.aborted);assert.equal(restoreRoot.children.length,0);assert(buttons.every(b=>b.disabled));assert.equal(password.value,'');third.close();assert(buttons.every(b=>b.disabled));
	const disabledRoot=node('main');disabledRoot.ownerDocument=root.ownerDocument;mountOwner(disabledRoot,csrf);assert(!disabledRoot.children.some(e=>e.textContent==='履歴の復元へ'));
	context.location.protocol='http:';const insecure=node('main');insecure.ownerDocument=root.ownerDocument;mountOwner(insecure,csrf,options);const insecureOpen=insecure.children.at(-2);assert(insecureOpen.disabled);await insecureOpen.onclick();assert.equal(panels.length,3);
	assert.deepEqual(calls,['/api/v1/owner-login-begin','/api/v1/owner-authenticate']);assert(beforeOperations.includes(-1));
}
async function testBackupRestoreUi(){
	const {mountHistoryRestoreFromBackup}=require('../configurator/manager-history-restore.js');
	const rows=[{id:1,flags:3,name:'現用'},{id:2,flags:4,name:'保護'},{id:3,flags:0,name:'旧履歴'}];
	function node(tag){return {tag,textContent:'',_value:'',files:[],get value(){return this._value;},set value(v){this._value=v;if(!v&&this.type==='file')this.files=[];},children:[],checked:false,disabled:false,append(...items){this.children.push(...items);},replaceChildren(...items){this.children=items;},setAttribute(k,v){this[k]=v;}};}
	function mount(){
		const f=fixture(),root=node('main'),doc={createElement(tag){const e=node(tag);e.ownerDocument=doc;return e;}};root.ownerDocument=doc;let count=0,closed=0,valid=true,fail=false;const buffers=[];
		const cryptoAdapter={MAX_CIPHER:10,MAX_KEY:10,async prepareHistoryRestoreTransfer(opts){++count;buffers.push(opts.cipher);if(opts.keyData)buffers.push(opts.keyData);assert.equal(opts.entryId,20);assert.equal(opts.revision,7);assert.equal(opts.destination,0);assert(opts.isCurrent(7,0));assert(!opts.isCurrent(8,0));assert.equal(opts.passphrase,'test only');assert.deepEqual([...opts.cipher],[0xc3,1,1]);if(opts.method==='key')assert.deepEqual([...opts.keyData],[0xc5,1]);else assert.equal(opts.keyData,null);if(fail)throw Error('mock decryption failure');return opts.encryptEntry(Uint8Array.of(1,2),7,0);}};
		const ui=mountHistoryRestoreFromBackup(root,f.client,7,rows,{cryptoAdapter,isCurrent:()=>valid,encryptEntry:async(entry,r,d)=>{assert.deepEqual([...entry],[1,2]);assert.equal(r,7);assert.equal(d,0);const data=Uint8Array.of(0xc3,1,42);buffers.push(data);return data;}},()=>++closed);
		const [fields,panel]=root.children,[,fileLabel,methodLabel,keyLabel,passwordLabel,sourceLabel]=fields.children;
		const [file,method,key,password,source]=[fileLabel,methodLabel,keyLabel,passwordLabel,sourceLabel].map(x=>x.children[0]);
		const [,,label,prepare,status,,,,,cancel]=panel.children,destination=label.children[0],close=panel.children.at(-1);
		const select=(e,bytes)=>{const data=Uint8Array.from(bytes);e.value='fixture';e.files=[{size:data.length,stream:()=>new ReadableStream({start(c){c.enqueue(data);c.close();}})}];e.onchange();return data;};
		function fill(mode='passphrase'){method.value=mode;method.onchange();const cipher=select(file,[0xc3,1,1]);if(mode==='key')select(key,[0xc5,1]);password.value='test only';password.oninput();source.value='20';source.oninput();destination.value='0';destination.onchange();return cipher;}
		return {root,f,ui,file,method,key,password,source,fields,prepare,status,cancel,close,select,fill,buffers,get count(){return count;},get closed(){return closed;},set fail(v){fail=v;},set valid(v){valid=v;}};
	}
	for(const mode of ['passphrase','key']){
		const u=mount();assert(u.prepare.disabled);const cipher=u.fill(mode);assert(!u.prepare.disabled);assert.equal(u.key.disabled,mode==='passphrase');await u.prepare.onclick();assert.equal(u.count,1);assert.deepEqual(u.f.calls,['prepare']);assert(u.fields.disabled);assert(u.close.disabled);assert.equal(u.file.value,'');assert.equal(u.key.value,'');assert.equal(u.password.value,'');assert(cipher.every(x=>!x));assert(u.buffers.every(b=>b.every(x=>!x)));await u.cancel.onclick();u.close.onclick();assert.equal(u.closed,1);assert.equal(u.root.children.length,0);
	}
	let u=mount();u.fill();u.source.value='0';u.source.oninput();assert(u.prepare.disabled);u.source.value='20';u.source.oninput();u.select(u.file,new Uint8Array(11));assert(u.prepare.disabled);u.fill();u.fail=true;await u.prepare.onclick();assert.equal(u.count,1);assert.equal(u.f.calls.length,0);assert(!u.fields.disabled);assert.match(u.status.textContent,/準備に失敗/);assert(u.prepare.disabled);u.fill();u.fail=false;await u.prepare.onclick();assert.equal(u.count,2);assert.deepEqual(u.f.calls,['prepare']);u.ui.clear();
	u=mount();u.fill();let cancelled=0;const first=Uint8Array.of(0xc3);
	u.file.files=[{size:3,stream:()=>new ReadableStream({start(c){c.enqueue(first);},cancel(){++cancelled;}})}];
	const task=u.prepare.onclick();await Promise.resolve();assert(first.every(x=>!x));
	u.ui.clear();await task;assert.equal(cancelled,1);assert.equal(u.count,0);assert.equal(u.f.calls.length,0);assert.equal(u.root.children.length,0);
	for(const [part,close] of [[Uint8Array.of(0xc3,1,1,1),false],[Uint8Array.of(0xc3,1),true]]){
		u=mount();u.fill('key');const bytes=u.select(u.file,[0xc3,1,1]);cancelled=0;
		u.key.files=[{size:3,stream:()=>new ReadableStream({start(c){c.enqueue(part);if(close)c.close();},cancel(){++cancelled;}})}];
		await u.prepare.onclick();assert.equal(u.count,0);assert.equal(u.f.calls.length,0);assert(part.every(x=>!x));assert(bytes.every(x=>!x));assert.equal(cancelled,close?0:1);
	}
	u=mount();u.fill();u.valid=false;await u.prepare.onclick();assert.equal(u.count,0);assert.equal(u.f.calls.length,0);assert(!u.fields.disabled);u.ui.clear();
}
(async()=>{testPreview();await testWholeClient();await testClient();await testHttp();await testHttpStream();await testRestoreUi();await testOwnerRestore();await testBackupRestoreUi();console.log('Manager history restore client PASS');})().catch(e=>{console.error(e);process.exitCode=1;});
