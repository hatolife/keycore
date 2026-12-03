const assert=require('node:assert/strict');
const {createEntropySupplier}=require('../configurator/entropy-supplier.js');
async function test(){
	let now=0,calls=0,body,signal,complete,timeout;
	Object.defineProperty(globalThis,'performance',{configurable:true,value:{now:()=>now}});
	Object.defineProperty(globalThis,'crypto',{configurable:true,value:{getRandomValues(bytes){bytes.fill(0x35);return bytes;}}});
	globalThis.setInterval=()=>1;
	globalThis.clearInterval=()=>{};
	globalThis.setTimeout=(fn,ms)=>{assert.equal(ms,10000);assert.equal(timeout,undefined);timeout=fn;return 2;};
	globalThis.clearTimeout=id=>{assert.equal(id,2);timeout=undefined;};
	globalThis.fetch=(_,opts)=>{
		++calls;body=opts.body;signal=opts.signal;
		return new Promise((resolve,reject)=>{
			complete=resolve;
			signal.addEventListener('abort',()=>reject(new Error('aborted')),{once:true});
		});
	};
	const s=createEntropySupplier('0123456789abcdef0123456789abcdef');
	assert.equal(s.start(),true);assert.equal(calls,1);assert.equal(typeof timeout,'function');
	now=10000;timeout();assert.equal(signal.aborted,true);
	await Promise.resolve();assert.equal(timeout,undefined);assert.ok(body.every(x=>x===0));
	const retry=s.supply();assert.equal(calls,2);assert.equal(signal.aborted,false);
	complete({ok:true});assert.equal(await retry,true);assert.equal(timeout,undefined);assert.ok(body.every(x=>x===0));
	now=11000;const stopped=s.supply();assert.equal(calls,3);s.stop();assert.equal(signal.aborted,true);
	assert.equal(await stopped,false);assert.equal(timeout,undefined);assert.ok(body.every(x=>x===0));
	console.log('entropy supplier timeout PASS');
}
test().catch(e=>{console.error(e);process.exitCode=1;});
