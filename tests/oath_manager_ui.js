const assert=require('node:assert/strict');
const {mountOathManager}=require('../configurator/manager-oath-ui.js');
function node(tag='div'){
	return {tag,children:[],textContent:'',value:'',checked:false,disabled:false,attrs:{},append(...items){this.children.push(...items);},replaceChildren(...items){this.children=items;},setAttribute(k,v){this.attrs[k]=v;}};
}
function find(root,predicate){if(predicate(root))return root;for(const c of root.children||[]){const found=find(c,predicate);if(found)return found;}return null;}
async function main(){
	const root=node();root.ownerDocument={createElement:node};const row={id:2n,issuer:'<service>',account:'example',type:'hotp',algorithm:'SHA1',digits:6,exhausted:false};let resultCode=null,registered=null,copied='',reads=0,invalidations=0;
	const client={refresh:async()=>({generation:1,rows:[row]}),invalidate(){++invalidations;},wipeCode(){if(resultCode)resultCode.fill(0);resultCode=null;},register:async(r,p,c)=>{assert(c&&r.account==='example');registered=r.secret;r.secret.fill(0);p.fill(0);return {status:'saved'};},remove:async(r,p,c)=>{assert.equal(r,row);assert(c);p.fill(0);return {status:'unknown'};},synchronize:async(p,c)=>{assert(c);p.fill(0);return {status:'saved'};},read:async(r,m,p,c)=>{assert.equal(r,row);assert(c);p.fill(0);++reads;resultCode=Uint8Array.of(48,48,48,49,50,51);return {status:'code',mode:m,code:resultCode};}};
	const panel=mountOathManager(root,client,{clipboard:{writeText:async value=>{copied=value;}}});
	const byText=text=>find(root,e=>e.tag==='button'&&e.textContent===text),byLabel=text=>find(root,e=>e.attrs?.['aria-label']===text),status=find(root,e=>e.attrs?.role==='status');
	const password=byLabel('操作別再認証用パスフレーズ'),secret=byLabel('Base32またはotpauth URI'),confirm=byLabel('登録内容を確認'),deleteConfirm=byLabel('削除対象を確認');
	assert(byText('選択項目を削除').disabled);await byText('一覧を取得').onclick();assert(!byText('コード表示').disabled);
	secret.value='otpauth://totp/Test:example?secret=GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ';await byText('登録候補を確認').onclick();assert.equal(secret.value,'');assert(byText('この内容を登録').disabled);confirm.checked=true;confirm.onchange();password.value='test-password';await byText('この内容を登録').onclick();assert(registered.every(x=>!x));assert.equal(password.value,'');assert.match(status.textContent,/操作完了/);
	await byText('一覧を取得').onclick();password.value='test-password';await byText('コード表示').onclick();assert.equal(reads,1);assert.equal(find(root,e=>e.tag==='pre').textContent,'000123');assert(byText('クリップボードにコピー').disabled);
	await byText('一覧を取得').onclick();assert.equal(find(root,e=>e.tag==='pre').textContent,'');password.value='test-password';await byText('コピー用コード取得').onclick();assert.equal(reads,2);assert.equal(find(root,e=>e.tag==='pre').textContent,'');assert.equal(copied,'');await byText('クリップボードにコピー').onclick();assert.equal(copied,'000123');assert(byText('クリップボードにコピー').disabled);
	await byText('一覧を取得').onclick();deleteConfirm.checked=true;deleteConfirm.onchange();password.value='test-password';await byText('選択項目を削除').onclick();assert.match(status.textContent,/再送せず/);
	await byText('一覧を取得').onclick();secret.value='GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ';byLabel('アカウント名').value='example';await byText('登録候補を確認').onclick();assert(!confirm.disabled);panel.reset();assert(confirm.disabled&&secret.value===''&&password.value==='');
	globalThis.createImageBitmap=async()=>({width:10,height:10,close(){}});globalThis.BarcodeDetector=class{async detect(){return [{format:'qr_code',rawValue:'otpauth://totp/Test:example?secret=GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ'}];}};await byText('一覧を取得').onclick();const image=byLabel('QR画像');image.files=[{type:'image/png',size:100}];await image.onchange();assert(!confirm.disabled);byText('登録候補を破棄').onclick();assert(confirm.disabled);const item={kind:'file',type:'image/png',getAsFile:()=>image.files[0]};await secret.onpaste({clipboardData:{items:[item]},preventDefault(){}});assert(!confirm.disabled);delete globalThis.BarcodeDetector;delete globalThis.createImageBitmap;
	panel.clear();assert.equal(root.children.length,0);assert.equal(invalidations,2);console.log('OATH manager UI PASS');
}
main().catch(error=>{console.error(error);process.exitCode=1;});
