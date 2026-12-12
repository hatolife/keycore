const assert=require('node:assert/strict'), fs=require('node:fs'),path=require('node:path'),vm=require('node:vm');
const {webcrypto}=require('node:crypto');
const root=path.resolve(__dirname,'..');
const progress=vm.runInNewContext(fs.readFileSync(path.join(root,'configurator/recovery_revocation.js'),'utf8')+'\nRecoveryRevocationProgress;', {Uint8Array,Map,TextEncoder,crypto:webcrypto});
const id=n=>n.toString(16).padStart(32,'0');
const inventory={version:3,items:[{id:id(1),kind:'u2f',device:'lost',account:'a'},{id:id(2),kind:'totp',device:'lost',account:'b'},{id:id(3),kind:'manager-pin',device:'lost',account:''}],replacements:{}};
async function main(){
	const states=new Map([[id(2),'confirmed'],[id(1),'checking']]);
	const encoded=await progress.encode(inventory,states);
	assert.equal(encoded.length,74);assert.deepEqual([...await progress.restore(inventory,encoded)],[[id(1),'checking'],[id(2),'confirmed']]);
	assert.deepEqual(encoded,await progress.encode(inventory,new Map([...states].reverse())));
	assert.deepEqual([...await progress.restore(inventory,await progress.encode(inventory,new Map()))],[]);
	for(let n=0;n<encoded.length;++n){assert.throws(()=>progress.decode(encoded.subarray(0,n)));}
	for(const off of [0,4,5,6,56,73]){const bad=encoded.slice();bad[off]=255;assert.throws(()=>progress.decode(bad));}
	const duplicate=encoded.slice();duplicate.set(duplicate.subarray(40,56),57);assert.throws(()=>progress.decode(duplicate));
	const reversed=encoded.slice();reversed.set(encoded.subarray(57,74),40);reversed.set(encoded.subarray(40,57),57);assert.throws(()=>progress.decode(reversed));
	const unknown=encoded.slice();unknown[72]=4;await assert.rejects(progress.restore(inventory,unknown));
	const pin=encoded.slice();pin[72]=3;await assert.rejects(progress.restore(inventory,pin));
	const mismatch=encoded.slice();mismatch[8]^=1;await assert.rejects(progress.restore(inventory,mismatch));
	for(const copy of [{...inventory,items:inventory.items.slice().reverse()},{...inventory,items:inventory.items.map(i=>({...i,device:'different'}))}]){await assert.rejects(progress.restore(copy,encoded));}
	for(const state of ['pending','invalid']){await assert.rejects(progress.encode(inventory,new Map([[id(1),state]])));}
	await assert.rejects(progress.encode(inventory,new Map([[id(3),'confirmed']])));await assert.rejects(progress.encode(inventory,new Map([[id(4),'checking']])));
	// v4の対応表を含む台帳全体に進捗を拘束する。表示範囲で保存対象を切り捨てない。
	const a='kc1-00112233445566778899aabbccddeeff',b='kc1-00112233445566778899aabbccddee00';
	const v4={...inventory,version:4,device_ids:{[id(1)]:a,[id(2)]:b}};
	const bound=await progress.encode(v4,states);
	assert.deepEqual([...await progress.restore(v4,bound)],[[id(1),'checking'],[id(2),'confirmed']]);
	assert.deepEqual(bound,await progress.encode(v4,new Map([...states].reverse())));
	for(const copy of [inventory,{...v4,device_ids:{}},{...v4,device_ids:{[id(1)]:b,[id(2)]:a}},{...v4,device_ids:{...v4.device_ids,[id(3)]:a}},{...v4,device_ids:{[id(1)]:a}}]){await assert.rejects(progress.restore(copy,bound));}
	await assert.rejects(progress.restore(v4,encoded));
	console.log('Revocation progress codec PASS');
}
main().catch(error=>{console.error(error.message);process.exitCode=1;});
