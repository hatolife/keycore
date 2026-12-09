const assert=require('node:assert/strict');
const clientModule=require('../configurator/manager-oath.js');
const importer=require('../configurator/oath-import.js');
const prefix='/api/v1/oath-',view=b=>new DataView(b.buffer,b.byteOffset,b.byteLength);
function list(){const b=new Uint8Array(33);b.set([75,67,79,76,1,1,0,0]);const v=view(b);v.setUint32(8,7,true);v.setBigUint64(12,9007199254740993n,true);b[20]=1;b[22]=6;v.setUint16(26,1,true);v.setUint16(28,2,true);b.set([65,98,99],30);return b;}
function listV2(enabled=5,fresh=1,physical=0){const old=list(),b=new Uint8Array(36);b.set(old.subarray(0,30));b[4]=2;b.set([enabled,fresh,physical],30);b.set(old.subarray(30),33);return b;}
function frame(n,id){const b=new Uint8Array(n);if(n===4)view(b).setUint32(0,Number(id),true);else view(b).setBigUint64(0,id,true);return b;}
function code(){const b=frame(15,9007199254740993n);b[8]=6;b.set([48,48,48,49,50,51],9);return b;}
async function main(){
	let calls=[],bodies=[],replies=[],failure='',mode='read',restricted=false,physical=false,physicalFresh=false,elapsed=0,aborted=0;
	const request=async(path,body)=>{
		calls.push(path);bodies.push(body);if(path===failure)throw Error('test');let response;
		if(path===prefix+'list')response=physicalFresh?listV2(4,4,4):physical?listV2(3,0,3):restricted?listV2():list();else if(path===prefix+'prepare'){assert([1,2,3,4,5,8,9,10,11].includes(body[0]));if(body[0]===1)assert(body.length===677&&view(body).getUint32(1,true)===7&&body[5]===75);if([4,5,8,9,11].includes(body[0]))assert(view(body).getBigUint64(1,true)===9007199254740993n);if(body[0]===10){assert.equal(body.length,17);assert.equal(view(body).getUint32(1,true),7);assert.equal(view(body).getBigUint64(5,true),9007199254740993n);assert.deepEqual(Array.from(body.slice(13)),[3,1,2,1]);}response=frame(8,9n);}
		else if(path===prefix+'auth-begin')response=frame(4,2n);else if(path==='/api/v1/owner-authenticate'){assert.equal(view(body).getUint32(0,true),2);assert.equal(body.length,12);response=new Uint8Array(0);}
		else if(path===prefix+'commit')response=mode==='read'?code():frame(9,mode==='register'?10n:0n);else if(path===prefix+'cancel')response=new Uint8Array(0);else throw Error('unexpected');replies.push(response);return response;
	};request.abort=()=>++aborted;
	const client=clientModule.createClient(request,{wall:()=>1234567890000,monotonic:()=>{const n=elapsed;elapsed+=100;return n;}}),password=()=>new Uint8Array(8).fill(42);
	let catalog=await client.refresh();assert.equal(catalog.rows[0].id,9007199254740993n);assert.equal(catalog.rows[0].account,'bc');
	for(const change of [b=>b[4]=2,b=>b[5]=6,b=>b[6]=1,b=>b[22]=5,b=>b[23]=2,b=>b[30]=0]){const b=list();change(b);assert.throws(()=>clientModule.decodeList(b));}assert.throws(()=>clientModule.decodeList(list().subarray(0,32)));
	assert.deepEqual(clientModule.decodeList(listV2()).rows[0].policy,{enabled:5,fresh:1,physical:0});for(const b of [listV2(16),listV2(1,2),listV2(1,0,4)])assert.throws(()=>clientModule.decodeList(b));
	restricted=true;catalog=await client.refresh();calls=[];const denied=password();assert.equal((await client.read(catalog.rows[0],'copy',denied,true)).status,'denied');assert(denied.every(x=>!x)&&calls.length===0);restricted=false;catalog=await client.refresh();
	let pw=password(),result=await client.read(catalog.rows[0],'display',pw,true);assert.equal(result.status,'code');assert.equal(new TextDecoder().decode(result.code),'000123');assert(pw.every(x=>!x));assert(bodies.every(b=>b.every(x=>!x)));assert(replies.every(b=>b.every(x=>!x)));client.wipeCode();assert(result.code.every(x=>!x));
	catalog=await client.refresh();mode='register';const record=importer.parseUri('otpauth://totp/Test:example?secret=GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ');pw=password();result=await client.register(record,pw,true);assert.equal(result.status,'saved');assert.equal(result.id,10n);assert(record.secret.every(x=>!x)&&pw.every(x=>!x));
	catalog=await client.refresh();mode='delete';failure=prefix+'commit';calls=[];result=await client.remove(catalog.rows[0],password(),true);assert.equal(result.status,'unknown');assert.equal(calls.filter(x=>x===prefix+'commit').length,1);assert(!calls.includes(prefix+'cancel'));
	failure=prefix+'auth-begin';catalog=await client.refresh();calls=[];result=await client.remove(catalog.rows[0],password(),true);assert.equal(result.status,'denied');assert(calls.includes(prefix+'cancel')&&!calls.includes(prefix+'commit'));
	failure='';mode='sync';result=await client.synchronize(password(),true);assert.equal(result.status,'saved');
	catalog=await client.refresh();mode='read';result=await client.read(catalog.rows[0],'copy',password(),true);assert.equal(result.mode,'copy');client.invalidate();assert(result.code.every(x=>!x));assert.equal(aborted,1);
	// 物理承認を要求する取得は準備と確定を分離し、別種類の確定・期限超過・再送を拒否する。
	physical=true;catalog=await client.refresh();calls=[];pw=password();result=await client.read(catalog.rows[0],'display',pw,true);assert.equal(result.status,'prepared');assert(pw.every(x=>!x)&&!calls.includes(prefix+'commit'));assert.equal(await client.refresh(),null);assert.equal((await client.finishFeature(true)).status,'denied');assert.equal(await client.cancelFeature(),false);assert.equal((await client.finishRead(false)).status,'denied');
	result=await client.finishRead(true);assert.equal(result.status,'code');assert.equal(result.mode,'display');assert.equal(new TextDecoder().decode(result.code),'000123');assert.equal((await client.finishRead(true)).status,'denied');client.wipeCode();assert(result.code.every(x=>!x));
	catalog=await client.refresh();assert.equal((await client.read(catalog.rows[0],'copy',password(),true)).status,'prepared');elapsed+=30000;calls=[];assert.equal((await client.finishRead(true)).status,'denied');assert.deepEqual(calls,[prefix+'cancel']);
	catalog=await client.refresh();assert.equal((await client.read(catalog.rows[0],'copy',password(),true)).status,'prepared');assert(await client.cancelRead());assert.equal((await client.finishRead(true)).status,'denied');
	catalog=await client.refresh();assert.equal((await client.read(catalog.rows[0],'copy',password(),true)).status,'prepared');failure=prefix+'commit';calls=[];assert.equal((await client.finishRead(true)).status,'unknown');assert.deepEqual(calls,[prefix+'commit']);failure='';
	catalog=await client.refresh();mode='policy';calls=[];pw=password();assert.equal((await client.changePolicy(catalog.rows[0],{enabled:3,fresh:1,physical:2},pw,false)).status,'denied');assert(pw.every(x=>!x)&&calls.length===0);
	pw=password();assert.equal((await client.changePolicy(catalog.rows[0],{enabled:1,fresh:2,physical:0},pw,true)).status,'denied');assert(pw.every(x=>!x)&&calls.length===0);
	assert.equal((await client.changePolicy(catalog.rows[0],{enabled:3,fresh:1,physical:2},password(),true)).status,'saved');assert(calls.includes(prefix+'commit'));
	// 固定IDの再認証だけを行い、コードを受け取らない。
	physicalFresh=true;catalog=await client.refresh();mode='physical';calls=[];pw=password();assert.equal((await client.authorizePhysical(catalog.rows[0],pw,false)).status,'denied');assert(pw.every(x=>!x)&&calls.length===0);
	const row=catalog.rows[0];assert.equal((await client.authorizePhysical(row,password(),true)).status,'physical-ready');assert.equal((await client.authorizePhysical(row,password(),true)).status,'denied');assert.equal(calls.filter(x=>x===prefix+'commit').length,1);
	const slow=clientModule.createClient(request,{wall:()=>1,monotonic:(()=>{let n=0;return()=>{n+=2000;return n;};})()});calls=[];result=await slow.synchronize(password(),true);assert.equal(result.status,'denied');assert(calls.includes(prefix+'cancel')&&!calls.includes(prefix+'auth-begin'));
	// 通信の中断通知だけではPromiseが終了しない場合にも未送信パスフレーズを即時消去する。
	for(const stop of [prefix+'prepare',prefix+'auth-begin','/api/v1/owner-authenticate']){
		let release,delayedReply,aborts=0;const sequence=[],sent=[];
		const delayed=async(path,body)=>{
			sequence.push(path);sent.push(body);const reply=path===prefix+'list'?list():path===prefix+'prepare'?frame(8,9n):path===prefix+'auth-begin'?frame(4,2n):new Uint8Array(0);
			if(path===stop){delayedReply=reply;await new Promise(resolve=>{release=resolve;});}return reply;
		};delayed.abort=()=>++aborts;
		const c=clientModule.createClient(delayed),cat=await c.refresh(),p=password(),op=c.read(cat.rows[0],'display',p,true);
		for(let i=0;!release&&i<20;++i)await new Promise(resolve=>setImmediate(resolve));
		assert.equal(typeof release,'function');
		if(stop!=='/api/v1/owner-authenticate')assert(p.some(x=>x));
		const before=sequence.slice();c.invalidate();assert(p.every(x=>!x));assert.equal(aborts,1);
		release();assert.equal((await op).status,'denied');assert.deepEqual(sequence,before);assert(delayedReply.every(x=>!x));assert(sent.every(b=>b.every(x=>!x)));
		assert(await c.refresh());
	}
	console.log('OATH manager client PASS');
}
main().catch(error=>{console.error(error);process.exitCode=1;});
