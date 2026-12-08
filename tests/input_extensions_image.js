const assert=require('node:assert/strict');
const fs=require('node:fs');
const {encode,decode}=require('../configurator/kcix.js');
const g={board:0x53533434,keys:44,layers:5,reserved:(1n<<18n)|(1n<<20n)|(1n<<21n)};
const c={combos:[{keys:(1n<<1n)|(1n<<42n),layers:1,usage:104,mods:2}],steps:[{op:0,usage:105,mods:0,ms:0},{op:2,usage:0,mods:0,ms:20},{op:1,usage:105,mods:0,ms:0}],triggers:[{key:30,mods:2,layer:1,timeout:1000}],overrides:[{trigger:11,required:2,forbidden:0,suppress:2,replacement:106,replacementMods:0,layers:1}],comboTerm:30,macroKey:23};
const bytes=encode(c,g); assert.equal(bytes.length,78); assert.deepEqual(decode(bytes,g),c);
for(let i=0;i<bytes.length;i++){ const bad=bytes.slice(); bad[i]^=1; assert.throws(()=>decode(bad,g)); assert.throws(()=>decode(bytes.subarray(0,i),g)); }
assert.throws(()=>decode(bytes,{...g,board:g.board+1})); assert.throws(()=>decode(bytes,{...g,reserved:g.reserved|(1n<<42n)}));
for(const bad of [{macroKey:42},{triggers:[{...c.triggers[0],key:23}]},{steps:c.steps.slice(0,2)},{comboTerm:101},{overrides:[{...c.overrides[0],layers:32}]},{combos:[...c.combos,...c.combos]},{triggers:[{...c.triggers[0],timeout:60001}]}]){ assert.throws(()=>encode({...c,...bad},g)); }
for(const term of [1,240,10000]){ const config={...c,tappingTerm:term},image=encode(config,g); assert.equal(image[4],3); assert.equal(new DataView(image.buffer).getUint16(18,true),term); assert.deepEqual(decode(image,g),config); }
for(const term of [-1,10001,1.5,null])assert.throws(()=>encode({...c,tappingTerm:term},g));
assert.deepEqual(encode({...c,tappingTerm:0},g),bytes);
for(const delay of [1,5,100]){ const config={...c,debounceMs:delay},image=encode(config,g); assert.equal(image[4],4); assert.equal(image[7],delay); assert.deepEqual(decode(image,g),config); }
for(const delay of [-1,101,1.5,null])assert.throws(()=>encode({...c,debounceMs:delay},g));
assert.deepEqual(encode({...c,debounceMs:0},g),bytes);
for(const delay of [0,1,100]){ const config={...c,tapOnPress:true,...(delay?{debounceMs:delay}:{})},image=encode(config,g); assert.equal(image[4],5); assert.equal(image[7],128|delay); assert.deepEqual(decode(image,g),config); }
for(const policy of [0,1,null,'tap'])assert.throws(()=>encode({...c,tapOnPress:policy},g));
assert.deepEqual(encode({...c,tapOnPress:false},g),bytes);
const tapImage=encode({...c,tapOnPress:true,tappingTerm:240,debounceMs:5},g);
function changedImage(offset,value){const image=tapImage.slice();image[offset]=value;let crc=0xffffffff;for(const b of image.subarray(0,-4)){crc^=b;for(let i=0;i<8;i++)crc=(crc>>>1)^((crc&1)?0xedb88320:0);}new DataView(image.buffer).setUint32(image.length-4,(~crc)>>>0,true);return image;}
for(const value of [0,100,127,229,255])assert.throws(()=>decode(changedImage(7,value),g));
for(const version of [1,2,3,4,6])assert.throws(()=>decode(changedImage(4,version),g));
const wide={board:1,keys:64,layers:32,reserved:0n},full={combos:Array.from({length:16},(_,i)=>({keys:3n<<BigInt(2*i),layers:1,usage:4,mods:0})),steps:Array.from({length:64},(_,i)=>({op:i%2,usage:4,mods:0,ms:0})),triggers:Array.from({length:8},(_,i)=>({key:32+i,mods:1,layer:31,timeout:60000})),overrides:Array.from({length:32},(_,i)=>({trigger:4,required:1,forbidden:0,suppress:1,replacement:5,replacementMods:0,layers:2**i})),comboTerm:100,macroKey:63};
assert.equal(encode(full,wide).length,1112); assert.deepEqual(decode(encode(full,wide),wide),full);
const multi={...c,macroKey:64,macros:[{key:23,count:3},{key:24,count:2}],steps:[...c.steps,{op:0,usage:6,mods:0,ms:0},{op:1,usage:6,mods:0,ms:0}]};
const mb=encode(multi,g); assert.equal(mb[4],2); assert.equal(mb[39],24); assert.equal(mb[57],25); assert.deepEqual(decode(mb,g),multi);
const timedMulti={...multi,tappingTerm:240}; assert.equal(encode(timedMulti,g)[4],3); assert.deepEqual(decode(encode(timedMulti,g),g),timedMulti);
const debounceMulti={...timedMulti,debounceMs:5}; assert.equal(encode(debounceMulti,g)[4],4); assert.deepEqual(decode(encode(debounceMulti,g),g),debounceMulti);
const repeated={...multi,macros:[{key:23,count:3,repeat:2},multi.macros[1]]};
assert.deepEqual(decode(encode(repeated,g),g),{...multi,macros:[{key:23,count:6},multi.macros[1]],steps:[...c.steps,...multi.steps]});
for(const macros of [[{key:23,count:3,repeat:64},multi.macros[1]],[{key:18,count:3},multi.macros[1]],[{key:24,count:3},multi.macros[1]],[{key:23,count:2},{key:24,count:3}],[{key:23,count:3,repeat:0},multi.macros[1]]]){ assert.throws(()=>encode({...multi,macros},g)); }
if(process.argv[2]==='--record'){ fs.writeFileSync(1,bytes); }
else if(process.argv[2]==='--stdin'){ assert.deepEqual(decode(new Uint8Array(fs.readFileSync(0)),g),c); console.log('C++ → JS KCIX PASS'); }
else if(process.argv[2]==='--native'){
	const {execFileSync}=require('node:child_process'),native=process.argv[3];
	assert.deepEqual(decode(new Uint8Array(execFileSync(native,['--record'])),g),c);
	assert.match(execFileSync(native,['--stdin'],{input:bytes,encoding:'utf8'}),/KCIX PASS/);
	assert.deepEqual(new Uint8Array(execFileSync(native,['--record-tap'])),tapImage);
	assert.match(execFileSync(native,['--stdin-tap'],{input:tapImage,encoding:'utf8'}),/KCIX PASS/);
	console.log('KCIX JS/C++ PASS');
}
else{ console.log('KCIX JS PASS'); }
