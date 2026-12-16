const assert=require('node:assert/strict');
const {createPasskeyManager,createPasskeyHttpRequest}=require('../configurator/manager-passkeys.js');
const fields=['rp','service','account','name'];
function fixture(){
	const rows=[{rp:'a.invalid',service:'<b>試験</b>',account:'same',name:'表示名'},{rp:'b.invalid',service:'B',account:'same',name:''}];
	const calls=[];let view=0n,target=0n,selected=-1,pending=-1,auth=false,physical=false,mode='',reauth=true,approve=true;
	const frame=(length,fn)=>{const bytes=new Uint8Array(length);fn(new DataView(bytes.buffer),bytes);return bytes;};
	const row=entry=>{
		const parts=fields.map(key=>new TextEncoder().encode(entry[key]));
		return frame(parts.reduce((n,p)=>n+2+p.length,0),(v,b)=>{let at=0;for(const p of parts){v.setUint16(at,p.length,true);at+=2;b.set(p,at);at+=p.length;}});
	};
	const request=async(path,body)=>{
		const op=path.slice('/api/v1/passkeys-'.length);assert.equal(path,'/api/v1/passkeys-'+op);
		calls.push(op);const v=new DataView(body.buffer,body.byteOffset,body.byteLength);
		if(op==='open'){
			assert.equal(body.length,0);if(mode==='open-failure'){throw Error('disconnect');}
			++view;selected=-1;return frame(16,b=>{b.setBigUint64(0,view,true);b.setUint32(8,mode==='large'?1025:rows.length,true);b.setUint32(12,8-rows.length,true);});
		}
		if(op==='read'){
			assert.equal(body.length,12);assert.equal(v.getBigUint64(0,true),view);selected=v.getUint32(8,true);assert.ok(selected<rows.length);
			if(mode==='bad-row'){return Uint8Array.of(2,0,0xc0,0x80,0,0,0,0,0,0);}
			if(mode==='trailing'){const data=row(rows[selected]);return Uint8Array.from([...data,0]);}
			return row(rows[selected]);
		}
		if(op==='delete-prepare'){
			assert.equal(body.length,13);assert.equal(v.getBigUint64(0,true),view);assert.equal(v.getUint32(8,true),selected);assert.equal(body[12],1);
			pending=selected;auth=physical=false;++target;return frame(8,b=>b.setBigUint64(0,target,true));
		}
		assert.equal(body.length,8);assert.equal(v.getBigUint64(0,true),target);
		if(op==='delete-auth-begin'){assert.ok(pending>=0);return frame(4,b=>b.setUint32(0,7,true));}
		if(op==='delete-cancel'){pending=-1;auth=physical=false;return new Uint8Array();}
		if(op==='delete-commit'){
			assert.ok(auth&&physical&&pending>=0);rows.splice(pending,1);pending=-1;
			if(mode==='commit-loss'){throw Error('lost response');}
			if(mode==='refresh-loss'){mode='open-failure';}
			return new Uint8Array();
		}
		throw Error('Unexpected request');
	};
	const client=createPasskeyManager(request,async(id,t)=>{assert.equal(id,7);assert.equal(t,target);auth=reauth;return auth;},async t=>{assert.equal(t,target);physical=approve;return physical;});
	return {client,rows,calls,request,set mode(value){mode=value;},set reauth(value){reauth=value;},set physical(value){approve=value;}};
}
async function testCmHttp(){
	const csrf='0123456789abcdef0123456789abcdef';
	Object.defineProperty(globalThis,'location',{configurable:true,value:{protocol:'http:'}});
	Object.defineProperty(globalThis,'isSecureContext',{configurable:true,value:true});
	assert.throws(()=>createPasskeyHttpRequest(csrf));
	globalThis.location.protocol='https:';
	assert.throws(()=>createPasskeyHttpRequest('wrong'));
	let body,options,calls=0,mode='ok',resume;
	globalThis.fetch=async(path,opts)=>{
		++calls;assert.equal(path,'/api/v1/passkeys-cm-authenticate');assert.equal(opts.headers['X-KeyCore-CSRF'],csrf);
		assert.equal(opts.method,'POST');assert.equal(opts.mode,'same-origin');assert.equal(opts.redirect,'error');assert.equal(opts.cache,'no-store');assert.equal(opts.referrerPolicy,'same-origin');
		body=opts.body;options=opts;assert.equal(new TextDecoder().decode(body),'12345678');
		if(mode==='delay'){await new Promise(r=>resume=r);}
		return new Response(new Uint8Array(0),{status:mode==='denied'?403:200,headers:{'Content-Type':'application/octet-stream','Content-Length':mode==='oversize'?'1033':'0'}});
	};
	const request=createPasskeyHttpRequest(csrf),client=createPasskeyManager(request,async()=>true,async()=>true);
	assert.equal(await client.authenticate(''),false);assert.equal(await client.authenticate('a'.repeat(64)),false);assert.equal(await client.authenticate('x\0y'),false);assert.equal(calls,0);
	assert.equal(await client.authenticate('12345678'),true);assert.ok(body.every(x=>x===0));
	for(const value of ['denied','oversize']){mode=value;assert.equal(await client.authenticate('12345678'),false);assert.ok(body.every(x=>x===0));}
	mode='delay';const pending=client.authenticate('12345678');while(!resume){await Promise.resolve();}
	assert.equal(await client.authenticate('12345678'),false);assert.ok(body.every(x=>x===0));client.invalidate();assert.equal(options.signal.aborted,true);resume();assert.equal(await pending,false);assert.ok(body.every(x=>x===0));assert.equal(calls,4);
	await assert.rejects(()=>request('/api/v1/raw-ctap',new Uint8Array(0)));assert.equal(calls,4);
}
// 生成されたSecureページを実行し、所有者操作との排他・再認証・物理承認を確認する。
async function testIntegratedPage(){
	const fs=require('node:fs'),vm=require('node:vm'),crypto=require('node:crypto');
	for(const oath of [false,true]){
		const filename=oath?'manager_oath_passkey_ui_generated.hpp':'manager_passkey_ui_generated.hpp';
		const html=fs.readFileSync('keycore/include/keycore/'+filename,'utf8'),script=html.match(/<script>([\s\S]*?)<\/script>/)[1];
		assert.ok(html.includes('hash[]="'+crypto.createHash('sha256').update(script).digest('base64')+'"'));
		const handlers={},calls=[],bodies=[];let approved=false,removed=false,closed=false;
		const doc={hidden:false,createElement:tag=>node(tag),createTextNode:text=>node('#text',text),querySelector:()=>({content:'0123456789abcdef0123456789abcdef'}),getElementById:id=>roots[id],addEventListener:(k,f)=>handlers[k]=f};
		function node(tag,text=''){return {tag,ownerDocument:doc,children:[],textContent:text,value:'',disabled:false,checked:false,append(...items){this.children.push(...items);},replaceChildren(...items){this.children=items;},setAttribute(){},contains(x){return this===x||this.children.some(c=>c.contains(x));},createTHead(){const n=node('thead');this.append(n);return n;},createTBody(){const n=node('tbody');this.append(n);return n;},insertRow(){const n=node('tr');this.append(n);return n;},insertCell(){const n=node('td');this.append(n);return n;}};}
		const roots={editor:node('main'),passkeys:node('main'),oath:node('main')};
		const ctx={document:doc,window:{isSecureContext:true,addEventListener:(k,f)=>handlers[k]=f},location:{protocol:'https:'},isSecureContext:true,Uint8Array,DataView,TextEncoder,TextDecoder,AbortController,setTimeout,clearTimeout,fetch:async(path,o)=>{
			assert.equal(o.referrerPolicy,'same-origin');assert.equal(o.mode,'same-origin');assert.equal(o.headers['X-KeyCore-CSRF'],'0123456789abcdef0123456789abcdef');
			assert.equal(closed,false);const op=path.split('/').pop(),b=o.body,v=new DataView(b.buffer,b.byteOffset,b.length);calls.push(op);bodies.push(b);let r=new Uint8Array();
			if(op==='owner-login-begin')r=Uint8Array.of(1,0,0,0);
			else if(op==='owner-authenticate'){assert.equal(new TextDecoder().decode(b.slice(4)),'testpass');assert.equal(v.getUint32(0,true),calls.includes('passkeys-delete-auth-begin')?7:1);}
			else if(op==='passkeys-cm-authenticate'){assert.equal(new TextDecoder().decode(b),'1234');}
			else if(op==='passkeys-open'){r=new Uint8Array(16);const d=new DataView(r.buffer);d.setBigUint64(0,1n,true);d.setUint32(8,removed?0:1,true);d.setUint32(12,removed?8:7,true);}
			else if(op==='passkeys-read'){assert.equal(v.getBigUint64(0,true),1n);r=Uint8Array.of(9,0,...new TextEncoder().encode('a.invalid'),0,0,0,0,0,0);}
			else if(op==='passkeys-delete-prepare'){assert.equal(b[12],1);r=Uint8Array.of(2,0,0,0,0,0,0,0);}
			else if(op==='passkeys-delete-auth-begin'){assert.equal(v.getBigUint64(0,true),2n);r=Uint8Array.of(7,0,0,0);}
			else if(op==='passkeys-delete-commit'){assert(approved);assert.equal(v.getBigUint64(0,true),2n);removed=true;}
			else if(op==='passkeys-delete-cancel'){assert.equal(v.getBigUint64(0,true),2n);}
			else if(op!=='owner-logout')assert.fail(op);
			return new Response(r,{status:200,headers:{'Content-Type':'application/octet-stream','Content-Length':String(r.length)}});
		}};
		vm.runInNewContext(script,ctx);
		const all=root=>[root,...root.children.flatMap(all)],find=(root,tag,text)=>{const n=all(root).find(x=>x.tag===tag&&(text===undefined||x.textContent===text));assert.ok(n,tag+' '+text);return n;};
		const owner=roots.editor,passkeys=roots.passkeys,open=find(owner,'button','パスキー管理へ'),login=find(owner,'button','ログイン'),logout=find(owner,'button','ログアウト'),password=owner.children[2];
		assert(open.disabled);password.value='testpass';await login.onclick();assert(!open.disabled);await open.onclick();assert(logout.disabled&&open.disabled);
		const back=find(passkeys,'button','所有者画面に戻る'),cm=find(passkeys,'button','CTAP PINで認証'),refresh=find(passkeys,'button','一覧を取得');
		find(passkeys,'input').value='1234';await cm.onclick();await refresh.onclick();
		async function startDelete(){find(passkeys,'button','削除対象に選択').onclick();const check=all(passkeys).find(x=>x.type==='checkbox');check.checked=true;check.onchange();const pending=find(passkeys,'button','この1件を削除').onclick();for(let i=0;i<100&&!all(passkeys).some(x=>x.textContent==='再認証する');++i)await new Promise(r=>setImmediate(r));assert(back.disabled);return {pending};}
		try{
			let task=await startDelete();find(passkeys.children[1],'button','取消').onclick();await task.pending;assert(!calls.includes('passkeys-delete-commit')&&calls.includes('passkeys-delete-cancel'));
			find(passkeys,'input').value='1234';await cm.onclick();await refresh.onclick();
			task=await startDelete();const prompt=passkeys.children[1],input=find(prompt,'input');input.value='testpass';find(prompt,'button','再認証する').onclick();
			for(let i=0;i<100&&!all(prompt).some(x=>x.textContent==='本体の物理承認を行った');++i)await new Promise(r=>setImmediate(r));assert.equal(input.value,'');assert(!calls.includes('passkeys-delete-commit'));
			approved=true;find(prompt,'button','本体の物理承認を行った').onclick();await task.pending;assert(removed);assert.equal(calls.filter(x=>x==='passkeys-delete-commit').length,1);assert(!back.disabled);
			back.onclick();assert(!logout.disabled&&passkeys.children.length===0);await logout.onclick();assert(open.disabled);
			assert(bodies.filter((_,i)=>['owner-authenticate','passkeys-cm-authenticate'].includes(calls[i])).every(b=>b.every(x=>x===0)));
		}finally{closed=true;handlers.pagehide();}
	}
}
async function test(){
	await testCmHttp();
	await testIntegratedPage();
	{
		const f=fixture(),catalog=await f.client.refresh();assert.equal(catalog.existing,2);assert.equal(catalog.remaining,6);assert.equal(catalog.rows[0].service,'<b>試験</b>');assert.ok(Object.isFrozen(catalog.rows[0]));
		assert.equal((await f.client.remove({...catalog.rows[0]},true)).status,'denied');
		assert.equal((await f.client.remove(catalog.rows[0],false)).status,'denied');
		assert.deepEqual(f.calls,['open','read','read']);
		const result=await f.client.remove(catalog.rows[0],true);
		assert.equal(result.status,'deleted');assert.equal(result.catalog.existing,1);assert.equal(result.catalog.rows[0].rp,'b.invalid');
		assert.deepEqual(f.calls,['open','read','read','read','delete-prepare','delete-auth-begin','delete-commit','open','read']);
		assert.equal((await f.client.remove(catalog.rows[0],true)).status,'denied');
	}
	for(const reason of ['reauth','physical','changed']){
		const f=fixture(),catalog=await f.client.refresh();
		if(reason==='changed'){f.rows[0].account='other';}else{f[reason]=false;}
		assert.equal((await f.client.remove(catalog.rows[0],true)).status,'denied');
		assert.equal(f.rows.length,2);assert.ok(!f.calls.includes('delete-commit'));
		assert.equal(f.calls.includes('delete-cancel'),reason!=='changed');
	}
	for(const mode of ['commit-loss','refresh-loss']){
		const f=fixture(),catalog=await f.client.refresh();f.mode=mode;
		const result=await f.client.remove(catalog.rows[0],true);
		assert.equal(result.status,mode==='commit-loss'?'unknown':'deleted');assert.equal(result.catalog,null);
		assert.equal(f.calls.filter(x=>x==='delete-commit').length,1);assert.ok(!f.calls.includes('delete-cancel'));
		assert.equal((await f.client.remove(catalog.rows[0],true)).status,'denied');
		f.mode='';assert.equal((await f.client.refresh()).existing,1);
	}
	for(const mode of ['bad-row','large','trailing']){
		const f=fixture();f.mode=mode;assert.equal(await f.client.refresh(),null);assert.ok(!f.calls.includes('delete-prepare'));
	}
	{
		const f=fixture();let resume;
		const client=createPasskeyManager(async(path,body)=>{
			const response=await f.request(path,body);
			if(path.endsWith('-read')){await new Promise(r=>{resume=r;});}
			return response;
		},async()=>true,async()=>true);
		const pending=client.refresh();while(!resume){await Promise.resolve();}
		assert.equal(await client.refresh(),null);client.invalidate();resume();assert.equal(await pending,null);
		assert.deepEqual(f.calls,['open','read']);
	}
	{
		const f=fixture();let resume;
		const client=createPasskeyManager(f.request,()=>new Promise(r=>{resume=r;}),async()=>true);
		const catalog=await client.refresh(),pending=client.remove(catalog.rows[0],true);
		while(!resume){await Promise.resolve();}
		client.invalidate();resume(true);assert.equal((await pending).status,'denied');
		assert.ok(!f.calls.includes('delete-commit'));
	}
	{
		let resume,bytes;
		const request=async(_path,body)=>{bytes=body;await new Promise(resolve=>{resume=resolve;});return new Uint8Array();};
		const client=createPasskeyManager(request,async()=>true,async()=>true);
		const task=client.authenticate('1234');
		assert.ok(bytes.some(x=>x!==0));client.invalidate();
		assert.ok(bytes.every(x=>x===0));resume();assert.equal(await task,false);
	}
	{
		const f=fixture(),buffers=[];
		const client=createPasskeyManager(async(path,body)=>{
			const value=await f.request(path,body);buffers.push(value);return value;
		},async()=>true,async()=>true);
		assert.ok(await client.refresh());
		assert.ok(buffers.length>1&&buffers.every(b=>b.every(byte=>byte===0)));
	}
	console.log('manager passkey client tests PASS');
}
test().catch(e=>{console.error(e);process.exitCode=1;});
