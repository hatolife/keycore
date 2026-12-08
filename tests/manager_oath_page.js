const assert=require('node:assert/strict'),fs=require('node:fs'),vm=require('node:vm'),crypto=require('node:crypto');
function node(tag='div'){return {tag,children:[],textContent:'',value:'',checked:false,disabled:false,attrs:{},append(...items){this.children.push(...items);},replaceChildren(...items){this.children=items;},setAttribute(k,v){this.attrs[k]=v;}};}
function find(root,predicate){if(predicate(root))return root;for(const c of root.children){const found=find(c,predicate);if(found)return found;}return null;}
async function main(){
	const h=fs.readFileSync('keycore/include/keycore/manager_oath_ui_generated.hpp','utf8'),script=h.match(/<script>([\s\S]*?)<\/script>/)[1];assert(h.includes('hash[]="'+crypto.createHash('sha256').update(script).digest('base64')+'"'));
	const editor=node(),oath=node(),events={},calls=[],doc={createElement:node,getElementById:id=>id==='editor'?editor:oath,querySelector:()=>({content:'0123456789abcdef0123456789abcdef'}),addEventListener:(k,v)=>{events[k]=v;}};editor.ownerDocument=oath.ownerDocument=doc;
	const context={document:doc,window:{isSecureContext:true,addEventListener:(k,v)=>{events[k]=v;}},location:{protocol:'https:'},isSecureContext:true,performance,TextEncoder,TextDecoder,DataView,Uint8Array,AbortController,setTimeout,clearTimeout,fetch:async(path,o)=>{
		calls.push(path);assert.equal(o.headers['X-KeyCore-CSRF'],'0123456789abcdef0123456789abcdef');let bytes=new Uint8Array(0);
		if(path.endsWith('/owner-login-begin'))bytes=new Uint8Array([1,0,0,0]);
		else if(path.endsWith('/oath-list'))bytes=new Uint8Array([75,67,79,76,1,0,0,0,1,0,0,0]);
		else assert(['/api/v1/owner-authenticate','/api/v1/vault-unlock','/api/v1/vault-lock','/api/v1/owner-logout'].includes(path));
		return {ok:true,status:200,headers:{get:k=>k==='Content-Type'?'application/octet-stream':String(bytes.length)},arrayBuffer:async()=>bytes.buffer};
	}};
	vm.runInNewContext(script,context);const button=(root,text)=>find(root,e=>e.tag==='button'&&e.textContent===text),password=editor.children[2];
	assert.equal(oath.children.length,0);password.value='test-password';await button(editor,'ログイン').onclick();assert.equal(oath.children.length,0);
	async function unlock(){password.value='test-password';await button(editor,'保存庫解除').onclick();assert(button(oath,'一覧を取得'));await button(oath,'一覧を取得').onclick();assert(calls.includes('/api/v1/oath-list'));}
	await unlock();const seed=find(oath,e=>e.attrs['aria-label']==='Base32またはotpauth URI');seed.value='test-secret';await button(editor,'保存庫ロック').onclick();assert.equal(seed.value,'');assert.equal(oath.children.length,0);
	await unlock();events.pagehide();assert.equal(oath.children.length,0);assert(button(editor,'ログアウト').disabled);console.log('OATH generated page PASS');
}
main().catch(e=>{console.error(e);process.exitCode=1;});
