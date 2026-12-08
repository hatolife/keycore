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
function fixture(){
	let mode='',auth=true,resolve;const calls=[],buffers=[];
	const request=async(op,body)=>{calls.push(op);buffers.push(body);const v=new DataView(body.buffer,body.byteOffset,body.byteLength);
		if(op==='prepare'){assert.equal(v.getUint32(0,true),7);assert.equal(v.getUint32(4,true),0);assert.deepEqual([...body.slice(8)],[0xc3,1,42]);if(mode==='delay')await new Promise(r=>resolve=r);if(mode==='bad-preview'){const b=preview();b[7]=1;return b;}return preview();}
		assert.equal(v.getBigUint64(0,true),19n);if(op===mode)throw Error('Lost response');
		if(op==='auth-begin')return Uint8Array.of(5,0,0,0);if(op==='cancel')return new Uint8Array(0);return Uint8Array.of(op==='commit'?1:mode==='uncertain'?10:2);
	};
	let aborted=false;request.abort=()=>{aborted=true;};const client=createHistoryRestoreClient(request,async attempt=>{assert.equal(attempt,5);return auth;});
	return {client,calls,buffers,set mode(v){mode=v;},set auth(v){auth=v;},get resolve(){return resolve;},get aborted(){return aborted;}};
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
(async()=>{testPreview();await testClient();await testHttp();console.log('Manager history restore client PASS');})().catch(e=>{console.error(e);process.exitCode=1;});
