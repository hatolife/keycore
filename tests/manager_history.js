'use strict';
const assert=require('node:assert/strict');
const {createHistoryHttpRequest,createHistoryManager}=require('../configurator/manager-history.js');
function fixture(){
	let revision=7,mode='',calls=0,resume;const rows=[[1,3,'現用'],[2,4,'保護']];
	const request=async p=>{
		++calls;const r=new Uint8Array(16),v=new DataView(r.buffer),q=new DataView(p.buffer);r.set(p.slice(0,3));
		if(p[1]===20){r.set([3,3,3,1,1,1,10,48],4);v.setUint32(12,revision,true);if(mode==='bad-count'){r[8]=2;}}
		else{
			assert.equal(q.getUint32(4,true),revision);v.setUint32(4,revision,true);const [id,flags,name]=rows[p[8]],bytes=new TextEncoder().encode(name);
			if(p[1]===21){r[8]=p[8];v.setUint32(10,mode==='duplicate'?1:id,true);r[14]=flags;r[15]=bytes.length;}
			else{const padded=new Uint8Array(32);padded.set(bytes);if(mode==='padding'){padded[31]=1;}r.set(padded.slice(p[9]*8,p[9]*8+8),8);if(mode==='change'&&p[8]===1&&p[9]===3){revision++;}}
		}
		if(mode==='sequence'){r[2]^=1;}
		if(mode==='delay'){await new Promise(r=>resume=r);}
		return r;
	};
	return {client:createHistoryManager(request),rows,set mode(v){mode=v;},get calls(){return calls;},get resume(){return resume;}};
}
async function test(){
	const f=fixture(),value=await f.client.refresh();assert.deepEqual(value.entries.map(x=>x.name),['現用','保護']);assert.equal(f.calls,12);assert.ok(Object.isFrozen(value.entries[0]));
	for(const mode of ['bad-count','duplicate','padding','change','sequence']){const f=fixture();f.mode=mode;await assert.rejects(f.client.refresh());}
	const delayed=fixture();delayed.mode='delay';const task=delayed.client.refresh();await assert.rejects(delayed.client.refresh());delayed.client.invalidate();delayed.resume();await assert.rejects(task);assert.equal(delayed.calls,1);
	const csrf='0123456789abcdef0123456789abcdef';Object.defineProperty(globalThis,'location',{configurable:true,value:{protocol:'http:'}});Object.defineProperty(globalThis,'isSecureContext',{configurable:true,value:false,writable:true});
	assert.throws(()=>createHistoryHttpRequest(csrf,'secure'));assert.throws(()=>createHistoryHttpRequest('bad','basic'));
	const request=createHistoryHttpRequest(csrf,'basic'),packet=new Uint8Array(16);packet.set([1,20,1]);let count=0,mode='ok';
	globalThis.fetch=async(path,opts)=>{++count;assert.equal(path,'/api/v1/history-diagnostic');assert.equal(opts.headers['X-KeyCore-CSRF'],csrf);assert.equal(opts.mode,'same-origin');assert.equal(opts.redirect,'error');return new Response(packet,{status:mode==='denied'?403:200,headers:{'Content-Type':'application/octet-stream','Content-Length':mode==='length'?'17':'16'}});};
	assert.deepEqual(await request(packet),packet);
	for(const m of ['denied','length']){mode=m;await assert.rejects(request(packet));}
	const bad=packet.slice();bad[1]=23;await assert.rejects(request(bad));assert.equal(count,3);
	globalThis.location.protocol='https:';assert.throws(()=>createHistoryHttpRequest(csrf,'basic'));assert.throws(()=>createHistoryHttpRequest(csrf,'secure'));globalThis.isSecureContext=true;assert.equal(typeof createHistoryHttpRequest(csrf,'secure'),'function');
	console.log('Manager HTTP history PASS');
}
test().catch(e=>{console.error(e);process.exitCode=1;});
