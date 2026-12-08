const assert=require('node:assert/strict');
const fs=require('node:fs'),vm=require('node:vm'),path=require('node:path');
// 割当編集だけを検証する。登録・QRモジュールは使用しない。
const env={Uint8Array,DataView,TextEncoder,TextDecoder,performance,setTimeout,clearTimeout,KeyCoreOathImport:{},KeyCoreOathQr:{}};
vm.createContext(env);for(const name of ['manager-oath.js','manager-oath-ui.js'])vm.runInContext(fs.readFileSync(path.join(__dirname,'../configurator',name),'utf8'),env);
const api=vm.runInContext('KeyCoreOathManager',env),mount=vm.runInContext('mountOathManager',env);
const prefix='/api/v1/oath-',view=b=>new DataView(b.buffer,b.byteOffset,b.byteLength),id=9007199254740993n;
function list(g=7){const b=new Uint8Array(33);b.set([75,67,79,76,1,1,0,0]);const v=view(b);v.setUint32(8,g,true);v.setBigUint64(12,id,true);b[20]=1;b[22]=6;v.setUint16(26,1,true);v.setUint16(28,2,true);b.set([65,98,99],30);return b;}
function bindings(g=7,assigned=true){const b=new Uint8Array(48),v=view(b);v.setUint32(0,g,true);v.setBigUint64(4,24n,true);b.set([75,67,79,66,1,2,6,0],12);v.setUint32(20,0x53533434,true);v.setUint16(24,assigned?1:0,true);v.setUint16(26,2,true);if(assigned){b[29]=3;v.setBigUint64(30,id,true);}return b;}
function frame(n,id){const b=new Uint8Array(n);if(n===4)view(b).setUint32(0,Number(id),true);else view(b).setBigUint64(0,id,true);return b;}
function node(tag='div'){return {tag,children:[],textContent:'',value:'',checked:false,disabled:false,attrs:{},append(...items){this.children.push(...items);},replaceChildren(...items){this.children=items;},setAttribute(k,v){this.attrs[k]=v;}};}
function find(root,predicate){if(predicate(root))return root;for(const c of root.children||[]){const found=find(c,predicate);if(found)return found;}return null;}
async function main(){
	const catalog=api.decodeList(list()),image=api.decodeBindings(bindings(),catalog);assert.equal(image.entries[0].id,id);assert.equal(image.allowed,24n);
	for(const edit of [b=>b[0]=8,b=>b[16]=2,b=>b[17]=0,b=>b[18]=65,b=>b[19]=1,b=>b[20]=b[21]=b[22]=b[23]=0,b=>b[24]=3,b=>b[26]=1,b=>b[29]=2,b=>b[30]=0,b=>b[47]=1]){const b=bindings();edit(b);assert.throws(()=>api.decodeBindings(b,catalog));}
	assert.throws(()=>api.decodeBindings(bindings().subarray(0,47),catalog));const dup=bindings();dup[24]=2;dup.set(dup.subarray(28,38),38);assert.throws(()=>api.decodeBindings(dup,catalog));
	let g=7,assigned=true,mismatch=false,failCommit=false,calls=[],bodies=[],replies=[];
	const request=async(p,b)=>{calls.push(p);bodies.push(b);let r;if(p===prefix+'list')r=list(g);else if(p===prefix+'bindings')r=bindings(g+(mismatch?1:0),assigned);else if(p===prefix+'prepare'){assert.equal(b[0],6);assert.equal(b.length,15);assert.equal(view(b).getUint32(1,true),g);assert.equal(b[13],0);assert.equal(b[14],3);assert.equal(view(b).getBigUint64(5,true),assigned?0n:id);r=frame(8,9n);}else if(p===prefix+'auth-begin')r=frame(4,2n);else if(p==='/api/v1/owner-authenticate')r=new Uint8Array(0);else if(p===prefix+'commit'){++g;assigned=!assigned;if(failCommit)throw Error('test');r=frame(9,0n);}else throw Error('unexpected');replies.push(r);return r;};
	const client=api.createClient(request),pw=()=>new Uint8Array(8).fill(42);let c=await client.refresh();mismatch=true;assert.equal(await client.refreshBindings(),null);let secret=pw();assert.equal((await client.setBinding(0,3,null,secret,true)).status,'denied');assert(secret.every(x=>!x));mismatch=false;
	assert(await client.refreshBindings());assert.equal((await client.setBinding(0,2,null,pw(),true)).status,'denied');assert.equal((await client.setBinding(0,3,null,pw(),false)).status,'denied');assert.equal((await client.setBinding(0,3,null,pw(),true)).status,'saved');assert(bodies.every(b=>b.every(x=>!x))&&replies.every(b=>b.every(x=>!x)));
	c=await client.refresh();assert(await client.refreshBindings());failCommit=true;calls=[];assert.equal((await client.setBinding(0,3,c.rows[0],pw(),true)).status,'unknown');assert.equal(calls.filter(x=>x===prefix+'commit').length,1);assert(!calls.includes(prefix+'cancel'));failCommit=false;
	const root=node();root.ownerDocument={createElement:node};const panel=mount(root,client,{clipboard:null});const byText=t=>find(root,e=>e.tag==='button'&&e.textContent===t),byLabel=t=>find(root,e=>e.attrs?.['aria-label']===t);
	assert(byText('キー割当一覧を取得').disabled);await byText('一覧を取得').onclick();await byText('キー割当一覧を取得').onclick();const position=byLabel('物理キー割当位置'),confirm=byLabel('キー割当変更を確認'),password=byLabel('操作別再認証用パスフレーズ');assert.equal(position.children.length,4);assert.equal(position.value,'0:3');assert(byText('キー割当を解除').disabled);confirm.checked=true;confirm.onchange();assert(!byText('キー割当を解除').disabled);position.value='1:4';position.onchange();assert(!confirm.checked&&byText('選択項目を割当').disabled);position.value='0:3';position.onchange();confirm.checked=true;confirm.onchange();password.value='test-password';await byText('キー割当を解除').onclick();assert.equal(password.value,'');assert(byText('キー割当一覧を取得').disabled);panel.clear();assert.equal(root.children.length,0);
	console.log('OATH binding client/UI PASS');
}
main().catch(error=>{console.error(error);process.exitCode=1;});
