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
	const history=process.argv[3]==='--history';
	let pending=false;
	const c=api.connect({
		opened:true,
		async sendFeatureReport(id,packet){
			assert.equal(id,0);assert.equal(packet.length,16);assert(!pending);
			pending=true;seen.add(packet[1]);
			if(history)sim.stdin.write('H');
			sim.stdin.write(packet);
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
		if(history)assert.equal((await c.historyInfo()).source,1);
		else assert.equal(await c.historyInfo(),null);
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
		if(history){
			const commit=async(token,expected,command=null)=>{
				if(command){
					await c.bulkRequest(27);
					for(let off=0;off<48;off+=8)await c.bulkRequest(28,off,command.slice(off,off+8));
				}
				assert.equal(await c.saveReceipt(9,start.board,token,command?2:1),1);
				assert.equal((await c.approval()).waiting,true);
				assert.equal(await c.saveReceipt(10,start.board,token),1);
				// 試験機の走査用入力。HIDパケットでは承認させない。
				sim.stdin.write('P');
				for(let i=0;i<110;i++){
					const state=await c.saveReceipt(10,start.board,token);
					if(state!==1){assert.equal(state,expected);return;}
				}
				assert.fail('save did not finish');
			};
			await commit(1,2);
			sim.stdin.write('R');
			assert.deepEqual((await c.read()).actions,updated);
			assert.deepEqual(await c.readDance(actual),image);
			await commit(2,3);
			await c.write(43,4,[88,0,0,0],actual);
			await commit(3,2);
			const h=await c.historyInfo();
			assert.deepEqual([h.source,h.revision,h.historyCount,h.profileCount],[3,2,1,1]);
			const name=new TextEncoder().encode('評価プロファイル');
			const cmd=new Uint8Array(48);
			cmd.set([2,0,0,0,2,name.length,0,0,1]);cmd.set(name,16);
			await commit(4,2,cmd);
			const rows=await c.historyEntries(await c.historyInfo());
			assert.equal(rows[2].name,'評価プロファイル');
			cmd.fill(0);cmd.set([3,0,0,0,4,0,0,0,2]);
			await commit(5,2,cmd);
			assert.deepEqual((await c.read()).actions,updated);
			cmd.fill(0);cmd.set([4,0,0,0,3,0,0,0,3]);
			await commit(6,2,cmd);
			sim.stdin.write('R');
			assert.deepEqual(await c.get(43,4,5),[88,0,0,0]);
			assert.deepEqual(await c.readDance(actual),image);
			assert.equal((await c.historyInfo()).revision,5);
			for(const op of [10,21,22,27,28])assert(seen.has(op));
		}else await assert.rejects(c.saveReceipt(9,start.board,1),e=>e.saveCode===3);
		await c.request(18);assert(!(await c.approval()).basic);
		await assert.rejects(c.read(),e=>e.code===4);
		for(const op of [1,2,3,4,5,6,7,9,11,12,13,14,15,17,18,19,20])assert(seen.has(op));
	}finally{
		sim.stdin.end();
		const [code,signal]=await end;
		assert.equal(signal,null);assert.equal(code,0);
	}
	console.log(history?'FG16 WebHID / C++ history approval, save, restart, named profile and restore PASS':'FG16 WebHID / C++ 220 actions, 32 dance entries, lock and readback PASS');
}
run().catch(e=>{console.error(e);process.exitCode=1;});
