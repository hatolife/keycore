const assert=require('node:assert/strict');
const fs=require('node:fs'),vm=require('node:vm'),path=require('node:path');
const env={Uint8Array,DataView,TextEncoder,TextDecoder,performance,setTimeout,clearTimeout,KeyCoreOathImport:{},KeyCoreOathQr:{}};
vm.createContext(env);for(const name of ['manager-oath.js','manager-oath-ui.js'])vm.runInContext(fs.readFileSync(path.join(__dirname,'../configurator',name),'utf8'),env);
const api=vm.runInContext('KeyCoreOathManager',env),mount=vm.runInContext('mountOathManager',env),prefix='/api/v1/oath-';
function node(tag='div'){return {tag,children:[],textContent:'',value:'',checked:false,disabled:false,attrs:{},append(...items){this.children.push(...items);},replaceChildren(...items){this.children=items;},setAttribute(k,v){this.attrs[k]=v;}};}
function find(root,predicate){if(predicate(root))return root;for(const c of root.children||[]){const r=find(c,predicate);if(r)return r;}return null;}
async function main(){
	let state=1,clock=100,failCommit=false,failLock=false,prepared=false,approved=false,calls=[],bodies=[],replies=[];
	const request=async(p,b)=>{calls.push(p);bodies.push(b);let r;
		if(p===prefix+'feature-status'){assert.equal(b.length,0);r=new Uint8Array([state]);}
		else if(p===prefix+'feature-lock'){assert.equal(b.length,0);state=1;prepared=approved=false;if(failLock)throw Error('lost');r=new Uint8Array([state]);}
		else if(p===prefix+'prepare'){assert.equal(b.length,1);assert.equal(b[0],7);prepared=true;approved=false;r=new Uint8Array(8);r[0]=9;}
		else if(p===prefix+'auth-begin'){assert(prepared&&b[0]===9);r=new Uint8Array([2,0,0,0]);}
		else if(p==='/api/v1/owner-authenticate'){assert(prepared&&b[0]===2);r=new Uint8Array(0);}
		else if(p===prefix+'cancel'){assert.equal(b[0],9);prepared=approved=false;r=new Uint8Array(0);}
		else if(p===prefix+'commit'){assert(prepared&&approved&&b[0]===9);state=2;prepared=approved=false;if(failCommit)throw Error('lost');r=new Uint8Array(9);}
		else throw Error('unexpected');replies.push(r);return r;};
	const client=api.createClient(request,{monotonic:()=>clock}),pw=()=>new Uint8Array(8).fill(42);
	assert.equal(await client.featureState(),1);let secret=pw();assert.equal((await client.prepareFeature(secret)).status,'prepared');assert(secret.every(x=>!x));assert(!calls.includes(prefix+'commit'));assert.equal(await client.refresh(),null);assert.equal(await client.featureState(),null);assert.equal((await client.finishFeature(false)).status,'denied');approved=true;assert.equal((await client.finishFeature(true)).status,'saved');assert.equal(await client.featureState(),2);assert.equal(await client.featureState(true),1);
	assert.equal((await client.prepareFeature(pw())).status,'prepared');clock+=30000;assert.equal((await client.finishFeature(true)).status,'denied');assert(!prepared);assert.equal(calls.filter(x=>x===prefix+'commit').length,1);
	assert.equal((await client.prepareFeature(pw())).status,'prepared');assert(await client.cancelFeature());assert(!prepared);
	assert.equal((await client.prepareFeature(pw())).status,'prepared');approved=true;failCommit=true;calls=[];assert.equal((await client.finishFeature(true)).status,'unknown');assert.deepEqual(calls,[prefix+'commit']);failCommit=false;assert.equal(await client.featureState(),2);
	failLock=true;assert.equal(await client.featureState(true),null);failLock=false;assert.equal(await client.featureState(),1);state=3;assert.equal(await client.featureState(),null);state=1;
	assert.equal((await client.prepareFeature(pw())).status,'prepared');client.invalidate();assert.equal((await client.finishFeature(true)).status,'denied');assert.equal(await client.featureState(true),1);
	const root=node();root.ownerDocument={createElement:node};const panel=mount(root,client,{clipboard:null});const byText=t=>find(root,e=>e.tag==='button'&&e.textContent===t),password=find(root,e=>e.attrs?.['aria-label']==='操作別再認証用パスフレーズ');
	const refresh=byText('解除状態を取得'),prepare=byText('物理OTP解除を準備'),commit=byText('物理承認後に解除'),cancel=byText('解除準備を取消'),lock=byText('物理OTPをロック');
	assert(prepare.disabled&&commit.disabled&&cancel.disabled&&!lock.disabled);await refresh.onclick();assert(!prepare.disabled);password.value='test-password';await prepare.onclick();assert(password.value===''&&!commit.disabled&&!cancel.disabled&&refresh.disabled&&byText('一覧を取得').disabled);approved=true;await commit.onclick();assert(commit.disabled&&state===2&&find(root,e=>e.textContent.includes('解除済み（入力条件は別途必要）')));await lock.onclick();assert(state===1&&find(root,e=>e.textContent.includes('解除状態（最終確認）: ロック中')));panel.clear();assert.equal(root.children.length,0);
	assert(bodies.every(b=>b.every(x=>!x))&&replies.every(b=>b.every(x=>!x)));console.log('OATH feature client/UI PASS');
}
main().catch(error=>{console.error(error);process.exitCode=1;});
