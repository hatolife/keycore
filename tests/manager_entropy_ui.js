const assert=require('node:assert/strict');
const {mountEntropyCapture}=require('../configurator/manager-entropy-ui.js');
const csrf='0123456789abcdef0123456789abcdef';
let now=0,next=0,handler=null,calls=[],timers=new Map();
Object.defineProperty(globalThis,'performance',{configurable:true,value:{now:()=>now}});
Object.defineProperty(globalThis,'location',{configurable:true,value:{protocol:'https:'}});
globalThis.isSecureContext=true;
globalThis.addEventListener=(event,fn)=>{assert.equal(event,'pagehide');handler=fn;};
globalThis.removeEventListener=(event,fn)=>{assert.equal(event,'pagehide');assert.equal(handler,fn);handler=null;};
globalThis.setTimeout=(fn,ms)=>{timers.set(++next,{fn,at:now+ms});return next;};
globalThis.clearTimeout=id=>timers.delete(id);
function tick(ms){now+=ms;for(const [id,t] of Array.from(timers))if(t.at<=now&&timers.delete(id))t.fn();}
function node(tag){return {tag,children:[],textContent:'',disabled:false,append(...items){this.children.push(...items);},replaceChildren(...items){this.children=items;},setAttribute(){}};}
function mount(token=csrf){const root=node('div');root.ownerDocument={createElement:node};const panel=mountEntropyCapture(root,token);const [, ,begin,finish,cancel,status]=root.children[0].children;return {root,panel,begin,finish,cancel,status};}
const response=(size=0,ok=true,body=size)=>({ok,headers:{get:k=>k==='Content-Type'?'application/octet-stream':String(size)},arrayBuffer:async()=>new ArrayBuffer(body)});
let reply=()=>Promise.resolve(response());
globalThis.fetch=(path,opts)=>{assert(path.startsWith('/api/v1/entropy-capture-'));assert.equal(opts.method,'POST');assert.equal(opts.body.length,0);assert.equal(opts.headers['X-KeyCore-CSRF'],csrf);assert.equal(opts.credentials,'same-origin');assert.equal(opts.mode,'same-origin');assert.equal(opts.redirect,'error');calls.push({path,opts});return reply(opts);};
async function test(){
	let m=mount();assert(!m.begin.disabled&&m.finish.disabled&&m.cancel.disabled);await m.finish.onclick();assert.equal(calls.length,0);
	await m.begin.onclick();assert(m.begin.disabled&&!m.finish.disabled&&!m.cancel.disabled);await m.finish.onclick();assert(!m.begin.disabled&&m.finish.disabled&&m.status.textContent.includes('保証エントロピーは0'));assert.equal(timers.size,0);
	await m.begin.onclick();await m.cancel.onclick();assert(!m.begin.disabled&&m.status.textContent.includes('取消応答'));assert.deepEqual(calls.map(c=>c.path.split('-').pop()),['begin','finish','begin','cancel']);m.panel.clear();assert.equal(handler,null);
	m=mount();await m.begin.onclick();tick(30000);assert(m.begin.disabled&&m.finish.disabled&&m.cancel.disabled&&m.status.textContent.includes('確認できません'));await m.finish.onclick();assert.equal(calls.length,5);m.panel.clear();
	m=mount();reply=()=>Promise.resolve(response(0,true,1));await m.begin.onclick();assert(m.begin.disabled&&m.finish.disabled&&m.status.textContent.includes('確認できません'));m.panel.clear();
	m=mount();reply=()=>Promise.reject(Error('network'));await m.begin.onclick();assert(m.begin.disabled&&m.finish.disabled);m.panel.clear();
	m=mount();reply=opts=>new Promise((_,reject)=>opts.signal.addEventListener('abort',()=>reject(Error('abort')),{once:true}));const p=m.begin.onclick();await m.begin.onclick();assert.equal(calls.length,8);tick(10000);await p;assert(m.begin.disabled&&m.finish.disabled&&timers.size===0);m.panel.clear();
	m=mount();const pending=m.begin.onclick(),signal=calls.at(-1).opts.signal;handler();assert(signal.aborted&&m.root.children.length===0);await pending;assert(timers.size===0&&handler===null);
	globalThis.location.protocol='http:';m=mount();await m.begin.onclick();assert(m.begin.disabled&&m.finish.disabled&&m.cancel.disabled);assert.equal(calls.length,9);m.panel.clear();globalThis.location.protocol='https:';m=mount('bad');await m.begin.onclick();assert(m.begin.disabled&&calls.length===9);m.panel.clear();
	m=mount();reply=()=>Promise.resolve(response());await m.begin.onclick();reply=()=>Promise.reject(Error('lost finish'));await m.finish.onclick();assert(m.begin.disabled&&m.finish.disabled&&m.cancel.disabled);const count=calls.length;await m.finish.onclick();await m.cancel.onclick();assert.equal(calls.length,count);m.panel.clear();
	console.log('Manager entropy capture UI PASS');
}
test().catch(e=>{console.error(e);process.exitCode=1;});
