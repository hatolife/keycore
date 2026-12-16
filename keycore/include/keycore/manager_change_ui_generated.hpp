#pragma once
// scripts/sync_manager_owner_ui.py で生成する。直接編集しない。
namespace keycore { namespace manager_change_ui_detail {
static constexpr char after[]=R"HTML("><title>KeyCore Secure Manager</title></head><body><main><h1>KeyCore Secure Manager</h1><div id="editor"></div></main><script>'use strict';
function mountOwner(root,csrf,{beforeOperation=()=>{},vaultUnlocked=()=>{},oathControls=false,openPasskeys=null,openInventory=null,openHistoryRestore=null,enableChange=null}={}){
const doc=root.ownerDocument,el=(tag,text)=>{const e=doc.createElement(tag);if(text)e.textContent=text;return e;};
const password=el('input'),recovery=el('input'),token=el('pre'),status=el('p');
password.type=recovery.type='password';password.autocomplete=recovery.autocomplete='off';password.maxLength=128;recovery.maxLength=64;status.setAttribute('role','status');
const buttons=['初回登録の準備','物理承認後に登録開始','復旧キーを再入力して確認','二度目の物理承認後に確定','保存結果確認','登録・復旧取消','ログイン','保存庫解除','保存庫ロック','ログアウト','復旧の準備','物理承認後に復旧開始','新復旧キー取得'].map(s=>el('button',s));
if(oathControls)buttons.push(el('button','物理OTPの状態を取得'),el('button','物理OTPを停止'));
const passkeyIndex=buttons.length;if(openPasskeys)buttons.push(el('button','パスキー管理へ'));
const inventoryIndex=buttons.length;if(openInventory)buttons.push(el('button','認証情報台帳へ'));
const restoreIndex=buttons.length;if(typeof openHistoryRestore==='function')buttons.push(el('button','履歴の復元へ'));
const changeIndex=buttons.length;
const change=enableChange?enableChange(el,buttons):null;
for(const b of buttons)b.type='button';
const passwordLabel=el('label','専用パスフレーズ');
root.append(el('p','初回登録は未登録機器専用です。復旧では既存復旧キーと新パスフレーズが必要です。復旧キーは安全な場所へ保管してください。'),passwordLabel,password,el('label','復旧キー（64桁の16進数）'),recovery,token,...buttons,status);
if(change)root.insertBefore(change.fields,passwordLabel);
let stage='idle',id=null,busy=false,closed=false,controller=null,loginPassword=null,recovering=false,changing=false,vaultOpen=false,statusOnly=false,passkeyPanel=null,inventoryPanel=null,restorePanel=null,restoreEpoch=0;
const trusted=location.protocol==='https:'&&window.isSecureContext===true&&/^[0-9a-f]{32}$/.test(csrf);
function erase(){if(change)change.erase();password.value=recovery.value=token.textContent='';}
function forget(){erase();if(id)id.fill(0);id=null;statusOnly=false;}
function sync(){const allowed=statusOnly?[4]:{idle:[0,6,9,10],start:[1,5],recoverStart:[11,5],changeStart:[changeIndex+1,5],trial:[4,5],token:[12,5],recovery:[2,5],final:[3,5],queued:[4,5],owner:[7,8,9],unknown:[9]}[stage]||[];if(change){if(!statusOnly&&stage==='owner')allowed.push(changeIndex);change.sync(stage==='changeStart',trusted&&!closed&&!busy&&!statusOnly);passwordLabel.hidden=password.hidden=stage==='changeStart';}if(oathControls&&!statusOnly&&stage==='owner'&&!vaultOpen)allowed.push(13,14);if(openPasskeys&&!statusOnly&&stage==='owner')allowed.push(passkeyIndex);if(openInventory&&!statusOnly&&stage==='owner'&&vaultOpen)allowed.push(inventoryIndex);if(typeof openHistoryRestore==='function'&&!statusOnly&&stage==='owner')allowed.push(restoreIndex);buttons.forEach((b,i)=>b.disabled=!trusted||closed||busy||!allowed.includes(i));password.disabled=!trusted||closed||busy||statusOnly||!['idle','start','recoverStart','owner'].includes(stage);recovery.disabled=!trusted||closed||busy||statusOnly||!['recoverStart','recovery'].includes(stage);}
async function post(op,body,size){
const c=new AbortController();controller=c;const timer=setTimeout(()=>c.abort(),120000);
try{if(closed)throw Error('closed');const r=await fetch('/api/v1/'+op,{method:'POST',headers:{'Content-Type':'application/octet-stream','X-KeyCore-CSRF':csrf},body,credentials:'same-origin',mode:'same-origin',cache:'no-store',redirect:'error',referrerPolicy:'same-origin',signal:c.signal});if(closed||c.signal.aborted||!r.ok||r.headers.get('Content-Type')!=='application/octet-stream'||r.headers.get('Content-Length')!==String(size))throw Error('request failed');const data=new Uint8Array(await r.arrayBuffer());if(closed||c.signal.aborted||data.length!==size){data.fill(0);throw Error('response failed');}return data;}finally{clearTimeout(timer);controller=null;body.fill(0);}
}
const empty=()=>new Uint8Array(0),validId=b=>b.some(Boolean),replaceId=b=>{if(id)id.fill(0);id=b;};
function pass(){const b=new TextEncoder().encode(password.value);password.value='';if(b.length<8||b.length>128){b.fill(0);throw Error('password length');}return b;}
function recoveryInput(){const text=recovery.value;recovery.value='';token.textContent='';if(!/^[0-9a-fA-F]{64}$/.test(text))throw Error('recovery format');return Uint8Array.from(text.match(/../g),s=>parseInt(s,16));}
const operation=name=>'owner-'+(changing?'change':recovering?'recovery':'enrollment')+'-'+name;
function joined(prefix,secret){const b=new Uint8Array(prefix.length+secret.length);b.set(prefix);b.set(secret,prefix.length);secret.fill(0);return b;}
function run(i,fn,canPoll=false){buttons[i].onclick=async()=>{if(buttons[i].disabled)return;busy=true;sync();try{vaultOpen=false;beforeOperation(i);await fn();}catch(e){if(closed)return;if(canPoll&&id&&['trial','queued','cancelUnknown'].includes(stage)){erase();statusOnly=true;status.textContent='保存結果未確認。自動再送しません。結果確認だけを再試行できます。確認できない場合は再接続してください。';}else{forget();stage='unknown';status.textContent='結果未確認、または拒否されました。自動再送しません。本体状態を確認して再接続してください。';}}finally{busy=false;sync();}};}
run(0,async()=>{forget();changing=false;recovering=false;replaceId(await post('owner-enrollment-prepare',empty(),8));if(!validId(id))throw Error('id');stage='start';status.textContent='本体で最初の物理承認を行い、パスフレーズを入力してください。';});
run(1,async()=>{const data=await post('owner-enrollment-begin',joined(id,pass()),32);try{token.textContent=Array.from(data,x=>x.toString(16).padStart(2,'0')).join('');}finally{data.fill(0);}stage='recovery';status.textContent='復旧キーを保管し、確認欄へ再入力してください。';});
run(2,async()=>{const b=recoveryInput();erase();const next=await post(operation('confirm'),joined(id,b),8);if(!validId(next)||next.every((x,i)=>x===id[i])){next.fill(0);throw Error('id');}replaceId(next);stage='final';status.textContent='本体で二度目の物理承認を行ってください。';});
function result(b){const r=b[0];b.fill(0);if(r===1){if(stage!=='trial')stage='queued';status.textContent='処理中。結果を確認してください。';return;}if(r===5&&(recovering||changing)&&stage==='trial'){statusOnly=false;stage='token';status.textContent='新復旧キーを取得してください。';return;}forget();if(r===2){stage='idle';status.textContent=changing?'変更完了。旧パスフレーズと旧復旧キーは失効しました。新しいパスフレーズでログインしてください。':recovering?'復旧完了。新パスフレーズでログインしてください。':'登録完了。別途ログインしてください。';}else if(r===3){stage='idle';status.textContent=changing?'変更中断。試行回数が消費された可能性があります。再度ログインしてください。':recovering?'復旧中断。試行回数が消費された可能性があります。':'登録中断。';}else{stage='unknown';status.textContent='保存結果未確認。本体状態を確認して再接続してください。';}}
run(3,async()=>{stage='queued';result(await post(operation('commit'),id.slice(),1));},true);
run(4,async()=>result(await post(operation('status'),id.slice(),1)),true);
run(5,async()=>{erase();stage='cancelUnknown';const b=await post(operation('cancel'),id.slice(),1);if(b[0]!==3){b.fill(0);throw Error('cancel');}result(b);},true);
run(6,async()=>{const b=pass();loginPassword=b;try{const attempt=await post('owner-login-begin',empty(),4);try{if(!validId(attempt))throw Error('attempt');await post('owner-authenticate',joined(attempt,b),0);}finally{attempt.fill(0);}}finally{b.fill(0);loginPassword=null;}stage='owner';status.textContent='ログイン応答を確認しました。保存庫は別途解除してください。';});
run(7,async()=>{await post('vault-unlock',pass(),0);status.textContent='保存庫解除の応答を確認しました。';vaultUnlocked();vaultOpen=true;});
run(8,async()=>{erase();await post('vault-lock',empty(),0);status.textContent='保存庫ロックの応答を確認しました。';});
run(9,async()=>{forget();await post('owner-logout',empty(),0);stage='idle';status.textContent='ログアウト応答を確認しました。';});
run(10,async()=>{forget();changing=false;recovering=true;replaceId(await post(operation('prepare'),empty(),8));if(!validId(id))throw Error('id');stage='recoverStart';status.textContent='本体で最初の物理承認を行い、旧復旧キーと新パスフレーズを入力してください。';});
run(11,async()=>{const old=recoveryInput();try{const b=pass();try{const body=new Uint8Array(40+b.length);body.set(id);body.set(old,8);body.set(b,40);stage='trial';result(await post(operation('begin'),body,1));}finally{b.fill(0);}}finally{old.fill(0);}},true);
run(12,async()=>{const data=await post(operation('token'),id.slice(),32);try{token.textContent=Array.from(data,x=>x.toString(16).padStart(2,'0')).join('');}finally{data.fill(0);}stage='recovery';status.textContent='新復旧キーを保管し、確認欄へ再入力してください。旧復旧キーは保存完了まで保管してください。';});
if(change){
run(changeIndex,async()=>{
forget();changing=true;recovering=false;
replaceId(await post(operation('prepare'),empty(),8));if(!validId(id))throw Error('id');
stage='changeStart';
status.textContent='本体で最初の物理承認を行い、現在のパスフレーズと新しいパスフレーズを入力してください。復旧キーも更新します。';
});
run(changeIndex+1,async()=>{
const body=change.collect(id,status);if(!body)return;
erase();stage='trial';result(await post(operation('begin'),body,1));
},true);
}
if(oathControls){
async function feature(lock){
try{const data=await post(lock?'oath-feature-lock':'oath-feature-status',empty(),1);try{const state=data[0];if(state>2||(lock&&state===2))throw Error('state');status.textContent=(lock?'停止応答を確認しました。':'')+'物理OTP（取得時点）: '+['無効','ロック中','解除済み'][state];}finally{data.fill(0);}}
catch{if(!closed)status.textContent='物理OTPの状態を確認できません。未対応・認証失効・通信障害の可能性があります。自動再送しません。';}
}
run(13,()=>feature(false));run(14,()=>feature(true));
}
if(openPasskeys)run(passkeyIndex,async()=>{erase();stage='passkeys';passkeyPanel=openPasskeys(()=>{if(closed||stage!=='passkeys')return;if(passkeyPanel)passkeyPanel.clear();passkeyPanel=null;stage='owner';sync();});});
if(openInventory)run(inventoryIndex,async()=>{erase();stage='inventory';inventoryPanel=openInventory(()=>{if(closed||stage!=='inventory')return;if(inventoryPanel)inventoryPanel.clear();inventoryPanel=null;stage='owner';status.textContent='台帳表示を終了しました。再閲覧には保存庫を解除してください。';sync();});});
function clearRestore(){const panel=restorePanel;restorePanel=null;++restoreEpoch;if(panel)panel.clear();}
if(typeof openHistoryRestore==='function')run(restoreIndex,async()=>{
erase();stage='historyRestore';const session=++restoreEpoch;
const panel=openHistoryRestore(()=>{if(closed||stage!=='historyRestore'||session!==restoreEpoch)return;clearRestore();stage='owner';status.textContent='復元画面を終了しました。';sync();});
if(!panel||typeof panel.clear!=='function')throw Error('Invalid restore panel');
if(closed||stage!=='historyRestore'||session!==restoreEpoch){panel.clear();return;}restorePanel=panel;
});
function clear(){closed=true;if(loginPassword)loginPassword.fill(0);loginPassword=null;clearRestore();if(passkeyPanel)passkeyPanel.clear();passkeyPanel=null;if(inventoryPanel)inventoryPanel.clear();inventoryPanel=null;beforeOperation(-1);if(controller)controller.abort();forget();sync();status.textContent='画面を失効しました。本体状態を確認して再接続してください。';}
status.textContent=trusted?'操作を選択してください。':'検証済みHTTPSでのみ利用できます。';sync();return {clear};
}
function mountCredentialChange(el,buttons){
const current=el('input'),replacement=el('input'),again=el('input'),fields=el('div');
buttons.push(el('button','パスフレーズ変更の準備'),el('button','物理承認後に変更開始'));
buttons[5].textContent='登録・復旧・変更取消';
for(const [input,title] of [[current,'現在のパスフレーズ'],[replacement,'新しいパスフレーズ'],[again,'新しいパスフレーズ（確認）']]){
input.type='password';input.maxLength=128;input.autocomplete='off';
const label=el('label',title);label.append(input);fields.append(label);
}
function erase(){current.value=replacement.value=again.value='';}
function sync(visible,enabled){
fields.hidden=!visible;current.disabled=replacement.disabled=again.disabled=!visible||!enabled;
}
function collect(id,status){
let old=null,next=null;
try{
if(replacement.value!==again.value||replacement.value===current.value){
status.textContent='新しいパスフレーズは現在のものと異なる値を、確認欄と同じ内容で入力してください。';
return null;
}
old=new TextEncoder().encode(current.value);next=new TextEncoder().encode(replacement.value);
if([old,next].some(x=>x.length<8||x.length>128)){
status.textContent='パスフレーズはUTF-8で8〜128バイトにしてください。';return null;
}
const body=new Uint8Array(9+old.length+next.length);
body.set(id);body[8]=old.length;body.set(old,9);body.set(next,9+old.length);
return body;
}finally{if(old)old.fill(0);if(next)next.fill(0);erase();}
}
return {fields,erase,sync,collect};
}
const editor=mountOwner(document.getElementById('editor'),document.querySelector('meta[name=keycore-csrf]').content,{enableChange:mountCredentialChange});
window.addEventListener('pagehide',()=>editor.clear());
document.addEventListener('visibilitychange',()=>{if(document.hidden)editor.clear();});
</script></body></html>)HTML";
static constexpr char hash[]="BltQ2kbNYxQB1YfqOTSkv5Mmk671HhqDGm8RA67W2cY=";
}}
