const assert=require('node:assert/strict');
const {decodeBase32,parseUri}=require('../configurator/oath-import.js');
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
console.log('OATH import PASS');
