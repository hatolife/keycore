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
		assert.equal(opts.method,'POST');assert.equal(opts.mode,'same-origin');assert.equal(opts.redirect,'error');assert.equal(opts.cache,'no-store');assert.equal(opts.referrerPolicy,'no-referrer');
		body=opts.body;options=opts;assert.equal(new TextDecoder().decode(body),'12345678');
		if(mode==='delay'){await new Promise(r=>resume=r);}
		return new Response(new Uint8Array(0),{status:mode==='denied'?403:200,headers:{'Content-Type':'application/octet-stream','Content-Length':mode==='oversize'?'1033':'0'}});
	};
	const request=createPasskeyHttpRequest(csrf),client=createPasskeyManager(request,async()=>true,async()=>true);
	assert.equal(await client.authenticate(''),false);assert.equal(await client.authenticate('a'.repeat(64)),false);assert.equal(await client.authenticate('x\0y'),false);assert.equal(calls,0);
	assert.equal(await client.authenticate('12345678'),true);assert.ok(body.every(x=>x===0));
	for(const value of ['denied','oversize']){mode=value;assert.equal(await client.authenticate('12345678'),false);assert.ok(body.every(x=>x===0));}
	mode='delay';const pending=client.authenticate('12345678');while(!resume){await Promise.resolve();}
	assert.equal(await client.authenticate('12345678'),false);client.invalidate();assert.equal(options.signal.aborted,true);resume();assert.equal(await pending,false);assert.ok(body.every(x=>x===0));assert.equal(calls,4);
	await assert.rejects(()=>request('/api/v1/raw-ctap',new Uint8Array(0)));assert.equal(calls,4);
}
async function test(){
	await testCmHttp();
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
	console.log('manager passkey client tests PASS');
}
test().catch(e=>{console.error(e);process.exitCode=1;});
