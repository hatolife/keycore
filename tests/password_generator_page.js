'use strict';
const assert=require('node:assert/strict'),fs=require('node:fs'),path=require('node:path'),vm=require('node:vm'),{webcrypto,createHash}=require('node:crypto');
const html=fs.readFileSync(path.join(__dirname,'../configurator/password-generator.html'),'utf8');
const script=html.match(/<script>([\s\S]*?)<\/script>/)[1],style=html.match(/<style>([\s\S]*?)<\/style>/)[1];
for(const src of [script,style])assert.ok(html.includes("'sha256-"+createHash('sha256').update(src).digest('base64')+"'"));
const elements={},events={},docEvents={};
function el(id){return elements[id]??=( {checked:true,valueAsNumber:24,textContent:'',disabled:false,attrs:{},events:{},setAttribute(k,v){this.attrs[k]=v;},getAttribute(k){return this.attrs[k];},addEventListener(k,f){this.events[k]=f;}} );}
let now=0,focused=true,callback=null;
const document={getElementById:el,visibilityState:'visible',hasFocus:()=>focused,addEventListener(k,f){docEvents[k]=f;}};
const context=vm.createContext({document,window:{addEventListener(k,f){events[k]=f;}},isSecureContext:true,crypto:webcrypto,Date:{now:()=>now},performance:{now:()=>now},setTimeout:f=>{callback=f;return 1;},clearTimeout:()=>{callback=null;}});
vm.runInContext(script,context);
const call=expr=>vm.runInContext(expr,context);
const names=['lower','upper','digit','symbol'];
let cases=0;
for(let mask=1;mask<16;mask++)for(const length of [8,24,256])for(const exclude of [false,true]){
	const classes=names.filter((_,i)=>mask&(1<<i));
	const result=call(`generate(${length},${JSON.stringify(classes)},${exclude})`);
	assert.ok(result.length===length);
	const group=classes.map(c=>call(`groups.${c}`));
	assert.ok([...result].every(c=>group.some(g=>g.includes(c))));
	assert.ok(group.every(g=>[...result].some(c=>g.includes(c))));
	if(exclude)assert.ok(![...result].some(c=>'0O1Il|'.includes(c)));
	cases++;
}
assert.equal(cases,90);
for(const args of ['7,["lower"],false','257,["lower"],false','8,[],false','8,["lower","lower"],false','8,["toString"],false','8,["lower"],1'])assert.throws(()=>call(`generate(${args})`),/invalid options/);
assert.throws(()=>call('generate(8,["lower"],false,{getRandomValues(){throw Error("no RNG");}})'),/no RNG/);
assert.throws(()=>call('generate(8,["lower"],false,{getRandomValues(a){a.fill(255);}})'),/sampling limit/);
assert.throws(()=>call('generate(8,["lower","digit"],false,{getRandomValues(a){a.fill(0);}})'),/retry limit/);
// 棄却される値を先頭に置き、次の有効値から生成することを確認する。
assert.ok(call('generate(8,["lower"],false,{getRandomValues(a){a.fill(1);a[0]=255;}})')==='b'.repeat(8));
el('exclude').checked=false;
function start(){el('generate').onclick();assert.equal(el('reveal').disabled,false);assert.match(el('result').textContent,/^•{24}$/);}
function empty(){assert.equal(el('result').textContent,'');assert.equal(el('reveal').disabled,true);assert.equal(call('value.length'),0);assert.equal(callback,null);}
start();el('reveal').onclick();assert.ok(el('result').textContent.length===24&&!el('result').textContent.includes('•'));el('reveal').onclick();assert.match(el('result').textContent,/^•{24}$/);el('clear').onclick();empty();
for(const fn of [()=>events.blur(),()=>events.pagehide(),()=>docEvents.visibilitychange(),()=>el('length').events.input(),()=>el('symbol').events.change(),()=>callback()]){start();fn();empty();}
start();now+=60000;el('reveal').onclick();empty();focused=false;el('generate').onclick();empty();focused=true;document.visibilityState='hidden';el('generate').onclick();empty();document.visibilityState='visible';context.isSecureContext=false;el('generate').onclick();empty();context.isSecureContext=true;
start();context.crypto={getRandomValues(){throw Error('test RNG failure');}};el('generate').onclick();empty();assert.match(el('status').textContent,/生成できません/);
console.log('password generator: 90 combinations and lifecycle PASS');
