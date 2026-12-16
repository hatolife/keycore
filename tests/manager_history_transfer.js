'use strict';
const assert=require('node:assert/strict');
const {webcrypto}=require('node:crypto');
const {spawnSync}=require('node:child_process');
const {createHistoryTransferEncryptor,createHistoryTransferClient,historyTransferGrantRequest}=require('../configurator/manager-history-transfer.js');
const context={device:0x123456789abcdef0n,channel:1n,generation:1,session:1,revision:7,destination:2,whole:false};
const plain=n=>Uint8Array.from({length:n},(_,i)=>i%251);
function offer(n=3152){
	const b=new Uint8Array(96),v=new DataView(b.buffer);b.set([128,75,82,84,1,1,0,0]);v.setBigUint64(8,context.device,true);v.setBigUint64(16,context.channel,true);v.setUint32(24,context.generation,true);v.setUint32(28,context.session,true);v.setUint32(32,context.revision,true);v.setUint32(36,context.destination,true);v.setUint32(40,n,true);v.setBigUint64(44,1n,true);
	for(let i=52;i<64;i++)b[i]=i-19;
	for(let i=64;i<96;i++)b[i]=i-63;
	return b;
}
async function testClient(){
	for(const [whole,destination] of [[true,0],[false,0],[false,2]]){
		const scope={...context,whole,destination};let grant,valid=true,calls=0;
		const requestGrant=async(s,purpose,n)=>{
			assert.equal(s.whole,whole);assert.equal(s.destination,destination);assert(Object.isFrozen(s));
			grant=offer(n);grant[5]=purpose;grant[6]=Number(whole);
			new DataView(grant.buffer).setUint32(36,destination,true);calls++;return grant;
		};
		const client=createHistoryTransferClient({context:scope,isCurrent:()=>valid,requestGrant,cryptoProvider:webcrypto});
		await assert.rejects(client.encryptEntry(plain(3152),8,destination));
		await assert.rejects(client.encryptEntry(plain(whole?3152:20192),7,destination));
		assert.equal(calls,0);
		const prev=await client.encryptPrevious(plain(destination?3152:20192),7,destination);
		assert.equal(prev[5],destination?2:3);assert(grant.every(x=>!x));
		const task=client.encryptEntry(plain(whole?20192:3152),7,destination);
		await assert.rejects(client.encryptEntry(plain(3152),7,destination));
		assert.equal((await task)[6],Number(whole));assert(grant.every(x=>!x));
		const late=client.encryptEntry(plain(whole?20192:3152),7,destination);client.clear();
		await assert.rejects(late);assert(grant.every(x=>!x));assert.equal(calls,3);
	}
}
async function test(){
	{
		let called=0,body;
		const request=historyTransferGrantRequest(async(path,data)=>{
			++called;body=data;assert.equal(path,'/api/v1/history-restore-grant');
			assert.deepEqual([...data],[1,0,0,0,7,0,0,0,2,0,0,0,80,12,0,0]);return 'ok';
		});
		assert.equal(await request(context,1,3152),'ok');assert(body.every(x=>!x));
		await assert.rejects(request({...context,revision:0},1,3152));
		await assert.rejects(request({...context,whole:true},1,20192));
		await assert.rejects(request(context,3,20192));
		await assert.rejects(request(context,4,3152));
		await assert.rejects(request(context,1,65536));assert.equal(called,1);
	}
	await testClient();
	for(const n of [2032,3152]){
		const g=offer(n),original=g.slice(),entry=plain(n);const e=createHistoryTransferEncryptor(g,context,1,()=>true,webcrypto);const result=await e.seal(entry);
		assert(g.every(x=>!x));assert.deepEqual(entry,plain(n));assert.deepEqual(result.subarray(0,64),original.subarray(0,64));
		const key=await webcrypto.subtle.importKey('raw',original.subarray(64),'AES-GCM',false,['decrypt']);
		assert.deepEqual(new Uint8Array(await webcrypto.subtle.decrypt({name:'AES-GCM',iv:original.subarray(52,64),additionalData:original.subarray(0,64),tagLength:128},key,result.subarray(64))),entry);
		await assert.rejects(e.seal(entry));original.fill(0);
	}
	for(const offset of [0,4,5,6,7,8,16,24,28,32,36,40]){const g=offer();g[offset]^=1;assert.throws(()=>createHistoryTransferEncryptor(g,context,1,()=>true,webcrypto));assert(g.every(x=>!x));}
	for(const range of [[44,52],[52,64],[64,96]]){const g=offer();g.fill(0,...range);assert.throws(()=>createHistoryTransferEncryptor(g,context,1,()=>true,webcrypto));assert(g.every(x=>!x));}
	let g=offer(),e=createHistoryTransferEncryptor(g,context,1,()=>true,webcrypto);await assert.rejects(e.seal(plain(2032)));assert(g.every(x=>!x));await assert.rejects(e.seal(plain(3152)));
	g=offer();e=createHistoryTransferEncryptor(g,context,1,()=>true,webcrypto);e.clear();assert(g.every(x=>!x));await assert.rejects(e.seal(plain(3152)));
	let valid=true,release;g=offer();const delayed={subtle:{importKey:async(...args)=>{const key=await webcrypto.subtle.importKey(...args);return new Promise(r=>{release=()=>r(key);});},encrypt:()=>{throw Error('unexpected encryption');}}};e=createHistoryTransferEncryptor(g,context,1,()=>valid,delayed);const task=e.seal(plain(3152));while(!release)await new Promise(r=>setImmediate(r));valid=false;release();await assert.rejects(task);assert(g.every(x=>!x));
	let entered=false,finish;g=offer();valid=true;const slow={subtle:{importKey:(...args)=>webcrypto.subtle.importKey(...args),encrypt:async(...args)=>{const out=await webcrypto.subtle.encrypt(...args);entered=true;return new Promise(r=>{finish=()=>r(out);});}}};e=createHistoryTransferEncryptor(g,context,1,()=>valid,slow);const pending=e.seal(plain(3152));while(!entered)await new Promise(r=>setImmediate(r));e.clear();finish();await assert.rejects(pending);assert(g.every(x=>!x));
	if(process.argv[2]==='--native'){
		const native=process.argv[3],r=spawnSync(native,['--offer']);assert.equal(r.status,0,r.stderr.toString());const grant=new Uint8Array(r.stdout);r.stdout.fill(0);const view=new DataView(grant.buffer);
		const actual={...context,generation:view.getUint32(24,true),session:view.getUint32(28,true)};const enc=createHistoryTransferEncryptor(grant,actual,1,()=>true,webcrypto);const image=await enc.seal(plain(3152));assert(grant.every(x=>!x));
		const check=spawnSync(native,['--open'],{input:image});assert.equal(check.status,0,check.stderr.toString());image[64]^=1;const bad=spawnSync(native,['--open'],{input:image});assert.notEqual(bad.status,0);image.fill(0);
	}
	console.log('History transfer Web Crypto PASS');
}
test().catch(e=>{console.error(e);process.exitCode=1;});
