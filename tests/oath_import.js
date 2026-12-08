const assert=require('node:assert/strict');
const {decodeBase32,parseUri,encodeRegistration}=require('../configurator/oath-import.js');
const seed='GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ';
assert.equal(Buffer.from(decodeBase32(seed.toLowerCase())).toString(),'12345678901234567890');
const base='otpauth://totp/Example%3Aalice?secret='+seed;
let record=parseUri(base+'&issuer=Example&digits=8&algorithm=SHA256&period=60');
assert.equal(record.account,'alice'); assert.equal(record.issuer,'Example'); assert.equal(record.algorithm,'SHA256'); assert.equal(record.digits,8); assert.equal(record.period,60); assert.equal(record.counter,null);
record.secret.fill(0); assert(record.secret.every(x=>x===0));
record=parseUri(base.replace('/totp/','/hotp/')+'&counter=18446744073709551614');
assert.equal(record.counter,18446744073709551614n); assert.equal(record.period,null); record.secret.fill(0);
for(const text of [base+'&secret='+seed,base+'&issuer=Other',base+'&counter=0',base+'&period=0',base+'&period=121',base+'&digits=7',base+'&algorithm=MD5',base+'&unknown=1',base+'#secret',base+'&issuer=%FF',base+'&issuer=%00',base+'&issuer=',base.replace('alice',''),base.replace('otpauth','http'),base.replace(seed,'MZXW6'),base.replace(seed,seed+'='),base.replace(seed,seed+'AB'),base.replace('/totp/','/hotp/'),base.replace('/totp/','/hotp/')+'&counter=18446744073709551615',base.replace('/totp/','/hotp/')+'&counter=01',base.replace('/totp/','/hotp/')+'&counter=0&period=30','x'.repeat(4097)]){
	assert.throws(()=>parseUri(text),e=>e.message==='未対応または不正なOATH登録情報です。');
}
for(const text of ['', '0'.repeat(32), 'A'.repeat(27)+'=', 'A'.repeat(207), 'A'.repeat(26)+'=']){ assert.throws(()=>decodeBase32(text)); }
assert.equal(decodeBase32('A'.repeat(26)+'======').length,16);
assert.equal(decodeBase32('A'.repeat(205)).length,128);
const candidate=parseUri(base+'&issuer=Example&digits=8&algorithm=SHA256&period=60');
const encoded=encodeRegistration(candidate),view=new DataView(encoded.buffer);
assert.equal(encoded.length,672);assert.deepEqual(Array.from(encoded.slice(0,16)),[75,67,79,65,1,0,1,8,60,0,20,0,7,0,5,0]);
assert.equal(view.getBigUint64(16,true),0n);assert.equal(Buffer.from(encoded.slice(544,564)).toString(),'12345678901234567890');assert(encoded.slice(564).every(x=>x===0));
for(const bad of [{period:14},{counter:0n},{digits:7},{issuer:'\u0080'},{account:'あ'.repeat(86)},{account:'\ud800'},{account:''},{secret:new Uint8Array(15)}])assert.throws(()=>encodeRegistration({...candidate,...bad}));
const restricted=encodeRegistration({...candidate,policy:{enabled:5,fresh:1,physical:4}});assert.equal(restricted[4],2);assert.deepEqual(Array.from(restricted.slice(24,32)),[5,1,4,0,0,0,0,0]);restricted.fill(0);
for(const policy of [null,{enabled:16,fresh:0,physical:0},{enabled:1,fresh:2,physical:0},{enabled:1,fresh:0,physical:4},{enabled:1,fresh:-1,physical:0}])assert.throws(()=>encodeRegistration({...candidate,policy}));
const hotp=parseUri(base.replace('/totp/','/hotp/')+'&counter=18446744073709551614'),hotpBytes=encodeRegistration(hotp);
assert.equal(hotpBytes[5],1);assert.equal(new DataView(hotpBytes.buffer).getBigUint64(16,true),18446744073709551614n);hotp.secret.fill(0);hotpBytes.fill(0);
if(process.argv[2]==='--record'){require('node:fs').writeFileSync(1,encoded);}else{console.log('OATH import PASS');}
encoded.fill(0);candidate.secret.fill(0);
