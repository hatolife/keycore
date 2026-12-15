const assert=require('node:assert/strict'),fs=require('node:fs'),path=require('node:path'),vm=require('node:vm');
const backup=vm.runInThisContext(fs.readFileSync(path.join(__dirname,'../configurator/backup_document.js'),'utf8')+'\nRecoveryBackup;');
const bytes=value=>new TextEncoder().encode(JSON.stringify(value));
const raw=value=>new TextEncoder().encode(value);
const A='1'.repeat(32),B='2'.repeat(32),C='3'.repeat(32);
const id='kc1-00112233445566778899aabbccddeeff',other='kc1-00112233445566778899aabbccddee00';
const times=['created_at','registered_at','first_seen_at','last_verified_at','replaced_at','deleted_at','last_used_at'];
function doc(version,mapping={}){
	const items=[A,B,C].map(id=>({id,kind:'u2f',device:'同名',service:'Example',rp_id:'example.invalid',account:'test',comment:'試験',source:'device',presence:'present',pin_configured:null,recovery:'pending',times:Object.fromEntries(times.map(k=>[k,null])),...(version>=2?{display_label:''}:{})}));
	return {version,items,...(version>=3?{replacements:{[A]:B}}:{}),...(version===4?{device_ids:mapping}:{})};
}
function check(){
	for(const version of [1,2,3]){
		const d=bytes(doc(version));
		assert.equal(JSON.stringify(backup.decodeInventoryEvaluation(d)),JSON.stringify(backup.decodeInventory(d)));
	}
	const d=doc(4,{[A]:id,[B]:id}),data=bytes(d),result=backup.decodeInventoryEvaluation(data);
	assert.equal(JSON.stringify(result),JSON.stringify(d));
	assert(Object.isFrozen(result.device_ids)&&Object.isFrozen(result.items[0]));
	assert.equal(result.device_ids[C],undefined);
	assert.throws(()=>backup.decodeInventory(data));
	assert.throws(()=>backup.decodeInventory(data,true));
	const document=bytes({version:1,sections:{inventory:d}});
	assert.throws(()=>backup.decode(document));
	assert.throws(()=>backup.decode(document,true));
	const offline=backup.offline.decode(document);
	assert.ok(Object.isFrozen(offline.sections.inventory.device_ids));
	assert.deepEqual(backup.offline.select(offline,['inventory']),document);
	assert.throws(()=>backup.select(offline,['inventory']));
	assert.throws(()=>backup.select(offline,['inventory'],null,true));
	assert.throws(()=>backup.offline.select(JSON.parse(JSON.stringify(offline)),['inventory']));
	const legacy=backup.decode(bytes({version:1,sections:{inventory:doc(3)}}));
	assert.throws(()=>backup.offline.select(legacy,['inventory']));
	assert.throws(()=>backup.offline.decode(bytes({version:1,sections:{inventory:d,other:{}}})));
	assert.equal(backup.decodeInventoryEvaluation(bytes(doc(4,{}))).version,4);
	assert.equal(backup.decodeInventoryEvaluation(bytes(doc(4,{[A]:id,[B]:other}))).device_ids[B],other);
	for(const mapping of [[],null,{['9'.repeat(32)]:id},{[A]:'kc1-'+'0'.repeat(32)},{[A]:id.toUpperCase()},{[A]:id+'\n'},{[A]:null},{[A]:'0'.repeat(32)},{[A]:'kc2-'+id.slice(4)}]){
		assert.throws(()=>backup.decodeInventoryEvaluation(bytes(doc(4,mapping))));
		assert.throws(()=>backup.offline.decode(bytes({version:1,sections:{inventory:doc(4,mapping)}})));
	}
	for(const value of [{...d,version:3},{...d,device_ids:undefined},{...d,replacements:{[A]:B,[B]:A}},{...d,extra:true}]){
		assert.throws(()=>backup.decodeInventoryEvaluation(bytes(value)));
	}
	const json=JSON.stringify(d);
	assert.throws(()=>backup.decodeInventoryEvaluation(raw(json.replace('"device_ids":{','"device_ids":{"'+A+'":"'+other+'",'))));
	assert.throws(()=>backup.decodeInventoryEvaluation(raw(json.replace('"version":4','"version":4.0'))));
	for(let n=0;n<data.length;++n){assert.throws(()=>backup.decodeInventoryEvaluation(data.subarray(0,n)));}
	console.log('Recovery device inventory JS PASS');
}
check();
