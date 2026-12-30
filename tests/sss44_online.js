'use strict';
// 実際のオンライン設定クライアントとFG16のC++を接続し、要求・応答を16 Bのまま渡す。
const assert=require('node:assert/strict');
const fs=require('node:fs');
const {spawn}=require('node:child_process');
const {once}=require('node:events');
const html=fs.readFileSync(require('node:path').join(__dirname,'../configurator/online.html'),'utf8');
const script=html.split('<script>')[1].split('</script>')[0];
function section(a,b){
	const start=script.indexOf(a),end=script.indexOf(b,start);
	assert(start>=0 && end>start);
	return script.slice(start,end);
}
const api=new Function(section('function crc32','function isConfig')+section('async function boundedHid','let danceCandidate')+
	section('function describeDance','// END GENERATED KCTD CODEC')+section('function decodeBulk',"$('bulkFile').onchange")+`
	const LIMIT=8192,HID_TIMEOUT_MS=3000;
	let session=null,transportBlocked=false;
	function stopTransport(message){transportBlocked=true;return Error(message);}
	return {encode,encodeDance,connect(device){session=new Client(device);return session;}};
`)();
async function run(){
	const sim=spawn(process.argv[2],['--webhid'],{stdio:['pipe','pipe','inherit']});
	const end=once(sim,'exit');
	const out=sim.stdout[Symbol.asyncIterator]();
	const seen=new Set();
	let pending=false;
	const c=api.connect({
		opened:true,
		async sendFeatureReport(id,packet){
			assert.equal(id,0);assert.equal(packet.length,16);assert(!pending);
			pending=true;seen.add(packet[1]);sim.stdin.write(packet);
		},
		async receiveFeatureReport(id){
			assert.equal(id,0);assert(pending);
			const response=new Uint8Array(16);
			for(let i=0;i<16;){
				const {value,done}=await out.next();
				assert(!done);response.set(value,i);i+=value.length;
			}
			pending=false;return new DataView(response.buffer);
		}
	});
	try{
		assert((await c.approval()).allowed);
		assert.deepEqual((await c.gesture(0)).keys,[0,5]);
		assert.deepEqual((await c.gesture(1)).keys,[12,17]);
		const start=await c.read();
		assert.equal(start.board,0x46473136);assert.equal(start.layers,5);assert.equal(start.keys,44);
		assert.equal(await c.historyInfo(),null);
		await c.write(43,4,[87,0,0,0],start);
		assert.deepEqual(await c.get(43,4,5),[87,0,0,0]);
		const m=await c.read();
		const updated=m.actions.map((_,i)=>[4+i%180,i%8,0,0]);
		await c.apply(api.encode({...m,actions:updated}),m);
		const actual=await c.read();assert.deepEqual(actual.actions,updated);
		actual.dance=await c.readDance(actual);assert.equal(actual.dance.length,16);
		const records=Array.from({length:32},(_,key)=>({layer:0,key,term:190+key,
			taps:[[80,0,0,0],[81,0,0,0],[82,0,0,0]],hold:[0,0,2,0],multiHolds:[[83,0,0,0],null]}));
		const image=api.encodeDance(records,actual);assert.equal(image.length,1040);
		await c.applyDance(image,actual);
		assert.deepEqual(await c.readDance(actual),image);
		await assert.rejects(c.saveReceipt(9,start.board,1),e=>e.saveCode===3);
		await c.request(18);assert(!(await c.approval()).basic);
		await assert.rejects(c.read(),e=>e.code===4);
		for(const op of [1,2,3,4,5,6,7,9,11,12,13,14,15,17,18,19,20])assert(seen.has(op));
	}finally{
		sim.stdin.end();
		const [code,signal]=await end;
		assert.equal(signal,null);assert.equal(code,0);
	}
	console.log('FG16 WebHID / C++ 220 actions, 32 dance entries, lock and readback PASS');
}
run().catch(e=>{console.error(e);process.exitCode=1;});
