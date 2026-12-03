const assert=require('node:assert/strict');
const {createEntropySupplier}=require('../configurator/entropy-supplier.js');
async function test(){
	const csrf='0123456789abcdef0123456789abcdef';
	let now=0,calls=0,randomCalls=0,resolve,body,opts,timer;
	Object.defineProperty(globalThis,'performance',{configurable:true,value:{now:()=>now}});
	Object.defineProperty(globalThis,'crypto',{configurable:true,value:{getRandomValues(bytes){++randomCalls;bytes.fill(0xab);return bytes;}}});
	globalThis.setInterval=(fn,ms)=>{assert.equal(ms,60000);timer=fn;return 1;};
	globalThis.clearInterval=id=>{assert.equal(id,1);timer=null;};
	globalThis.fetch=(path,options)=>{
		++calls;assert.equal(path,'/api/v1/entropy-supplement');assert.equal(options.method,'POST');assert.equal(options.mode,'same-origin');assert.equal(options.redirect,'error');assert.equal(options.headers['X-KeyCore-CSRF'],csrf);
		assert.equal(options.body.length,64);assert.ok(options.body.every(x=>x===0xab));body=options.body;opts=options;
		return new Promise(r=>{resolve=r;});
	};
	assert.throws(()=>createEntropySupplier('invalid'));
	assert.throws(()=>createEntropySupplier(csrf,999));
	const s=createEntropySupplier(csrf);
	assert.equal(await s.supply(),false);assert.equal(calls,0);
	assert.equal(s.start(),true);assert.equal(s.start(),false);assert.equal(calls,1);assert.equal(randomCalls,1);
	assert.equal(await s.supply(),false);
	resolve({ok:true});await Promise.resolve();assert.ok(body.every(x=>x===0));
	now=999;assert.equal(await s.supply(),false);
	now=1000;const request=s.supply();assert.equal(calls,2);
	s.stop();assert.equal(timer,null);assert.equal(opts.signal.aborted,true);
	resolve({ok:true});assert.equal(await request,false);assert.ok(body.every(x=>x===0));
	assert.equal(await s.supply(),false);
	now=2000;assert.equal(s.start(),true);resolve({ok:false});await Promise.resolve();
	now=3000;const pending=s.supply();resolve({ok:true});assert.equal(await pending,true);
	now=63000;timer();assert.equal(calls,5);resolve({ok:true});await Promise.resolve();s.stop();
	console.log('entropy supplier tests PASS');
}
test().catch(e=>{console.error(e);process.exitCode=1;});
