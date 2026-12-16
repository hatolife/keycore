#pragma once
// scripts/sync_manager_owner_ui.py で生成する。直接編集しない。
namespace keycore { namespace manager_full_ui_detail {
static constexpr char after[]=R"HTML("><title>KeyCore Secure Manager</title></head><body><main><h1>KeyCore Secure Manager</h1><div id="editor"></div><div id="oath"></div><div id="passkeys"></div><div id="inventory"></div></main><script>'use strict';
// Secure専用。ブラウザの状態は表示制御にだけ使用し、本体の権限判定を代替しない。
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
	// 保存庫ロック中も所有者セッションだけで物理OTPを停止できる。旧サービスで未対応の場合も所有者画面を維持する。
	if(oathControls){
		async function feature(lock){
			try{const data=await post(lock?'oath-feature-lock':'oath-feature-status',empty(),1);try{const state=data[0];if(state>2||(lock&&state===2))throw Error('state');status.textContent=(lock?'停止応答を確認しました。':'')+'物理OTP（取得時点）: '+['無効','ロック中','解除済み'][state];}finally{data.fill(0);}}
			catch{if(!closed)status.textContent='物理OTPの状態を確認できません。未対応・認証失効・通信障害の可能性があります。自動再送しません。';}
		}
		run(13,()=>feature(false));run(14,()=>feature(true));
	}
	if(openPasskeys)run(passkeyIndex,async()=>{erase();stage='passkeys';passkeyPanel=openPasskeys(()=>{if(closed||stage!=='passkeys')return;if(passkeyPanel)passkeyPanel.clear();passkeyPanel=null;stage='owner';sync();});});
	if(openInventory)run(inventoryIndex,async()=>{erase();stage='inventory';inventoryPanel=openInventory(()=>{if(closed||stage!=='inventory')return;if(inventoryPanel)inventoryPanel.clear();inventoryPanel=null;stage='owner';status.textContent='台帳表示を終了しました。再閲覧には保存庫を解除してください。';sync();});});
	// 復元画面は信頼済み呼出し側が実転送処理とともに明示選択する。終了後の旧コールバックを再利用しない。
	function clearRestore(){const panel=restorePanel;restorePanel=null;++restoreEpoch;if(panel)panel.clear();}
	if(typeof openHistoryRestore==='function')run(restoreIndex,async()=>{
		erase();stage='historyRestore';const session=++restoreEpoch;
		const panel=openHistoryRestore(()=>{if(closed||stage!=='historyRestore'||session!==restoreEpoch)return;clearRestore();stage='owner';status.textContent='復元画面を終了しました。';sync();});
		if(!panel||typeof panel.clear!=='function')throw Error('Invalid restore panel');
		if(closed||stage!=='historyRestore'||session!==restoreEpoch){panel.clear();return;}restorePanel=panel;
	});
	// ページ失効時はローカル秘密を破棄する。送信済み処理や本体の失効をブラウザだけで保証しない。
	function clear(){closed=true;if(loginPassword)loginPassword.fill(0);loginPassword=null;clearRestore();if(passkeyPanel)passkeyPanel.clear();passkeyPanel=null;if(inventoryPanel)inventoryPanel.clear();inventoryPanel=null;beforeOperation(-1);if(controller)controller.abort();forget();sync();status.textContent='画面を失効しました。本体状態を確認して再接続してください。';}
	status.textContent=trusted?'操作を選択してください。':'検証済みHTTPSでのみ利用できます。';sync();return {clear};
}
// Base32およびotpauth URIをローカルで解析する。エラーに入力内容を含めない。
const KeyCoreOathImport=(()=>{
	const fail=()=>{ throw new Error('未対応または不正なOATH登録情報です。'); };
	function decodeBase32(text){
		if(typeof text!=='string' || text.length>208 || !/^[A-Za-z2-7]+={0,6}$/.test(text)){ fail(); }
		const raw=text.replace(/=+$/,'').toUpperCase(), padding=text.length-raw.length;
		const required=({0:0,2:6,4:4,5:3,7:1})[raw.length%8];
		if(required===undefined || (padding && padding!==required)){ fail(); }
		const size=Math.floor(raw.length*5/8);
		if(size<16 || size>128){ fail(); }
		const out=new Uint8Array(size); let bits=0, acc=0, pos=0;
		for(const ch of raw){ acc=(acc<<5)|'ABCDEFGHIJKLMNOPQRSTUVWXYZ234567'.indexOf(ch); bits+=5; if(bits>=8){ bits-=8; out[pos++]=acc>>bits; acc&=(1<<bits)-1; } }
		if(acc!==0){ out.fill(0); fail(); }
		return out;
	}
	function decodeText(s){
		let value; try{ value=decodeURIComponent(s); }catch{ fail(); }
		if(!value || value.length>256 || /[\u0000-\u001f\u007f]/.test(value)){ fail(); }
		return value;
	}
	function parseUri(text){
		if(typeof text!=='string' || text.length>4096 || /[\s#]/.test(text)){ fail(); }
		const match=/^otpauth:\/\/(totp|hotp)\/([^/?]+)\?(.+)$/.exec(text);
		if(!match){ fail(); }
		const type=match[1], label=decodeText(match[2]), params=new Map();
		for(const field of match[3].split('&')){
			const i=field.indexOf('='); if(i<=0){ fail(); }
			const key=field.slice(0,i); if(!['secret','issuer','algorithm','digits','period','counter'].includes(key) || params.has(key)){ fail(); }
			params.set(key,decodeText(field.slice(i+1)));
		}
		const algorithm=params.get('algorithm')||'SHA1', digits=params.get('digits')||'6', period=params.get('period')||'30';
		if(!['SHA1','SHA256','SHA512'].includes(algorithm) || !['6','8'].includes(digits)){ fail(); }
		let counter=null;
		if(type==='hotp'){
			const value=params.get('counter'); if(params.has('period') || !value || !/^(0|[1-9][0-9]{0,19})$/.test(value)){ fail(); }
			counter=BigInt(value); if(counter>=18446744073709551615n){ fail(); }
		}else if(params.has('counter') || !/^[1-9][0-9]{0,2}$/.test(period) || Number(period)<15 || Number(period)>120){ fail(); }
		const colon=label.indexOf(':'), prefix=colon<0?'':label.slice(0,colon).trim(), account=(colon<0?label:label.slice(colon+1)).trim(), issuer=params.get('issuer')||prefix;
		if(!account || (colon>=0 && !prefix) || (prefix && params.has('issuer') && prefix!==issuer)){ fail(); }
		const secret=decodeBase32(params.get('secret'));
		return {type,account,issuer,algorithm,digits:Number(digits),period:type==='totp'?Number(period):null,counter,secret};
	}
	// v1の既定条件およびv2の追加制限を正規化する。
	function validatePolicy(policy){
		if(policy===undefined)return Object.freeze({enabled:15,fresh:0,physical:0});
		if(!policy||!['enabled','fresh','physical'].every(k=>Number.isInteger(policy[k])&&policy[k]>=0&&policy[k]<=15)||(policy.fresh&~policy.enabled)||(policy.physical&~policy.enabled))fail();
		return Object.freeze({enabled:policy.enabled,fresh:policy.fresh,physical:policy.physical});
	}
	// KCOA v1/v2の登録候補を生成する。通信・保存・IDの割当は行わない。
	function encodeRegistration(record){
		if(!record || !['totp','hotp'].includes(record.type) || !['SHA1','SHA256','SHA512'].includes(record.algorithm) || ![6,8].includes(record.digits) || !(record.secret instanceof Uint8Array) || record.secret.length<16 || record.secret.length>128){ fail(); }
		const totp=record.type==='totp';
		if(totp?(!Number.isInteger(record.period)||record.period<15||record.period>120||record.counter!==null):(record.period!==null||typeof record.counter!=='bigint'||record.counter<0n||record.counter>=18446744073709551615n)){ fail(); }
		const encoder=new TextEncoder(),decoder=new TextDecoder('utf-8',{fatal:true,ignoreBOM:true});
		function text(value,required){
			if(typeof value!=='string'||value.length>256||(required&&!value)||/[\u0000-\u001f\u007f-\u009f]/u.test(value)){ fail(); }
			const bytes=encoder.encode(value); if(bytes.length>256||decoder.decode(bytes)!==value){ fail(); } return bytes;
		}
		const issuer=text(record.issuer,false),account=text(record.account,true),out=new Uint8Array(672),view=new DataView(out.buffer);
		const policy=validatePolicy(record.policy),extended=policy.enabled!==15||policy.fresh!==0||policy.physical!==0;
		out.set([75,67,79,65,extended?2:1,totp?0:1,['SHA1','SHA256','SHA512'].indexOf(record.algorithm),record.digits]);
		view.setUint16(8,totp?record.period:0,true);view.setUint16(10,record.secret.length,true);view.setUint16(12,issuer.length,true);view.setUint16(14,account.length,true);view.setBigUint64(16,totp?0n:record.counter,true);
		if(extended)out.set([policy.enabled,policy.fresh,policy.physical],24);
		out.set(issuer,32);out.set(account,288);out.set(record.secret,544);return out;
	}
	// 呼出し元は登録・取消時に返却バイト列を消去する。JS文字列の物理消去は保証できない。
	return Object.freeze({decodeBase32,parseUri,encodeRegistration,validatePolicy});
})();
if(typeof module!=='undefined' && module.exports){ module.exports=KeyCoreOathImport; }
// QR画像を外部通信なしで読み取る。未対応ブラウザではURI・Base32の手動入力を利用する。
const KeyCoreOathQr=(()=>{
	const importer=typeof module!=='undefined'&&module.exports?require('./oath-import.js'):KeyCoreOathImport;
	const MaxBytes=8*1024*1024,MaxPixels=12*1024*1024,MaxSide=4096;
	const types=['image/png','image/jpeg','image/webp'];
	const invalid=()=>new Error('未対応または不正なOATH QR画像です。');
	const unsupported=()=>new Error('このブラウザはQR画像の認識に対応していません。URIまたはBase32を入力してください。');
	// 認識器はローカル実装のみ。将来の同梱デコーダーも同じ契約で追加する。
	async function nativeDetector(){
		if(typeof globalThis.BarcodeDetector!=='function'){ throw unsupported(); }
		const Detector=globalThis.BarcodeDetector;
		if(typeof Detector.getSupportedFormats==='function' && !(await Detector.getSupportedFormats()).includes('qr_code')){ throw unsupported(); }
		return new Detector({formats:['qr_code']});
	}
	// 画像の取込みと認識を分離し、キャンセル時には返却済みシードも消去する。
	async function readImage(blob,{createBitmap=globalThis.createImageBitmap,createDetector=nativeDetector,alive=()=>true}={}){
		if(!blob || !types.includes(blob.type) || !Number.isSafeInteger(blob.size) || blob.size<1 || blob.size>MaxBytes || !alive()){ throw invalid(); }
		if(typeof createBitmap!=='function'){ throw unsupported(); }
		const detector=await createDetector();
		if(!detector || typeof detector.detect!=='function'){ throw unsupported(); }
		let bitmap;
		try{
			if(!alive()){ throw invalid(); }
			bitmap=await createBitmap(blob);
			if(!bitmap || !Number.isSafeInteger(bitmap.width) || !Number.isSafeInteger(bitmap.height) || bitmap.width<1 || bitmap.height<1 || bitmap.width>MaxSide || bitmap.height>MaxSide || bitmap.width*bitmap.height>MaxPixels || !alive()){ throw invalid(); }
			const results=await detector.detect(bitmap);
			if(!alive() || !Array.isArray(results) || results.length!==1 || results[0]?.format!=='qr_code' || typeof results[0].rawValue!=='string'){ throw invalid(); }
			const record=importer.parseUri(results[0].rawValue);
			if(!alive()){ record.secret.fill(0); throw invalid(); }
			return record;
		}catch{ throw invalid(); }
		finally{ if(bitmap && typeof bitmap.close==='function'){ bitmap.close(); } }
	}
	// pasteイベントの画像だけを受け取る。複数画像や文字列との自動連結は行わない。
	function clipboardImage(data){
		const images=Array.from(data?.items||[]).filter(item=>item.kind==='file' && String(item.type).startsWith('image/'));
		if(images.length!==1 || !types.includes(images[0].type)){ throw invalid(); }
		const blob=images[0].getAsFile();
		if(!blob || !types.includes(blob.type) || !Number.isSafeInteger(blob.size) || blob.size<1 || blob.size>MaxBytes){ throw invalid(); }
		return blob;
	}
	return Object.freeze({readImage,clipboardImage});
})();
if(typeof module!=='undefined'&&module.exports){ module.exports=KeyCoreOathQr; }
// Secure Managerの同一オリジン通信専用。要求・応答の機密バイト列は使用後に消去する。
const KeyCoreOathManager=(()=>{
	const importer=typeof module!=='undefined'&&module.exports?require('./oath-import.js'):KeyCoreOathImport;
	const prefix='/api/v1/oath-',paths=new Set(['list','bindings','feature-status','feature-lock','prepare','auth-begin','commit','cancel'].map(x=>prefix+x).concat('/api/v1/owner-authenticate'));
	const maxId=0xffffffffffffffffn,maxList=12+5*(21+512),maxBindings=4096,decoder=new TextDecoder('utf-8',{fatal:true,ignoreBOM:true});
	const fail=()=>{throw Error('OATH操作を確認できませんでした。');};
	const view=b=>new DataView(b.buffer,b.byteOffset,b.byteLength);
	const validId=id=>typeof id==='bigint'&&id>0n&&id<=maxId;
	const validGeneration=g=>Number.isInteger(g)&&g>0&&g<=0xffffffff;
	// 現在のUI経路が供給できる証拠の範囲だけを許可する。本体の判定は別途必須。
	function canOutput(row,bit){const p=importer.validatePolicy(row?.policy);return !!(p.enabled&bit);}
	function idFrame(id){if(!validId(id))fail();const b=new Uint8Array(8);view(b).setBigUint64(0,id,true);return b;}
	function decodeList(b){
		if(!(b instanceof Uint8Array)||b.length<12||b.length>maxList||b[0]!==75||b[1]!==67||b[2]!==79||b[3]!==76||![1,2].includes(b[4])||b[5]>5||b[6]||b[7])fail();
		const v=view(b),generation=v.getUint32(8,true),rows=[],ids=new Set();let at=12;const header=b[4]===2?21:18;
		if(!generation)fail();
		for(let i=0;i<b[5];++i){
			if(at+header>b.length)fail();
			const id=v.getBigUint64(at,true),kind=b[at+8],hash=b[at+9],digits=b[at+10],flags=b[at+11],period=v.getUint16(at+12,true),issuerSize=v.getUint16(at+14,true),accountSize=v.getUint16(at+16,true);const policy=importer.validatePolicy(header===21?{enabled:b[at+18],fresh:b[at+19],physical:b[at+20]}:undefined);at+=header;
			if(!validId(id)||ids.has(id)||kind>1||hash>2||![6,8].includes(digits)||flags>1||issuerSize>256||!accountSize||accountSize>256||at+issuerSize+accountSize>b.length||(kind===0?(period<15||period>120||flags!==0):period!==0))fail();
			const issuer=decoder.decode(b.subarray(at,at+issuerSize));at+=issuerSize;const account=decoder.decode(b.subarray(at,at+accountSize));at+=accountSize;
			if(/[\u0000-\u001f\u007f-\u009f]/u.test(issuer+account))fail();
			ids.add(id);rows.push(Object.freeze({id,type:kind===0?'totp':'hotp',algorithm:['SHA1','SHA256','SHA512'][hash],digits,exhausted:flags===1,period,issuer,account,policy}));
		}
		if(at!==b.length)fail();return Object.freeze({generation,rows:Object.freeze(rows)});
	}
	// KCOBの固定長・正規順・ID参照・保存世代を検証する。
	function decodeBindings(b,catalog){
		if(!(b instanceof Uint8Array)||b.length<38||b.length>maxBindings||!catalog||b[12]!==75||b[13]!==67||b[14]!==79||b[15]!==66||b[16]!==1||b[19])fail();
		const v=view(b),generation=v.getUint32(0,true),allowed=v.getBigUint64(4,true),layers=b[17],keys=b[18],board=v.getUint32(20,true),count=v.getUint16(24,true),capacity=v.getUint16(26,true),entries=[];
		if(!validGeneration(generation)||generation!==catalog.generation||!board||!layers||layers>32||!keys||keys>64||(allowed>>BigInt(keys))||!capacity||capacity>2048||count>capacity||b.length!==28+10*capacity)fail();
		let previous=-1;for(let i=0;i<capacity;++i){
			const at=28+10*i;if(i>=count){if(b.subarray(at,at+10).some(x=>x))fail();continue;}
			const layer=b[at],key=b[at+1],id=v.getBigUint64(at+2,true),position=layer*64+key;
			if(layer>=layers||key>=keys||!(allowed&(1n<<BigInt(key)))||position<=previous||!validId(id)||!catalog.rows.some(r=>r.id===id))fail();
			previous=position;entries.push(Object.freeze({layer,key,id}));
		}
		return Object.freeze({generation,board,allowed,layers,keys,capacity,entries:Object.freeze(entries)});
	}
	// バイナリ応答の長さを検査してから読み込む。所有者認証以外は短い期限を使用する。
	function createHttpRequest(csrf){
		if(globalThis.location?.protocol!=='https:'||globalThis.isSecureContext!==true||typeof csrf!=='string'||!/^[0-9a-f]{32}$/.test(csrf))fail();
		let pending=null;
		async function request(path,body){
			if(pending||!paths.has(path)||!(body instanceof Uint8Array)||body.length>677)fail();
			const controller=new AbortController();pending=controller;const timer=setTimeout(()=>controller.abort(),path==='/api/v1/owner-authenticate'?120000:5000);
			try{
				const r=await fetch(path,{method:'POST',headers:{'Content-Type':'application/octet-stream','X-KeyCore-CSRF':csrf},body,credentials:'same-origin',mode:'same-origin',cache:'no-store',redirect:'error',referrerPolicy:'no-referrer',signal:controller.signal});
				const length=r.headers.get('Content-Length');if(controller.signal.aborted||r.status!==200||r.headers.get('Content-Type')!=='application/octet-stream'||!length||!/^(0|[1-9][0-9]{0,3})$/.test(length)||Number(length)>(path===prefix+'bindings'?maxBindings:maxList))fail();
				const data=new Uint8Array(await r.arrayBuffer());if(controller.signal.aborted||data.length!==Number(length)){data.fill(0);fail();}return data;
			}finally{clearTimeout(timer);pending=null;body.fill(0);}
		}
		request.abort=()=>{if(pending)pending.abort();};return request;
	}
	// clientは一度に1操作だけを許可する。登録・削除・同期・コード取得は同じ予約手順を使用する。
	function createClient(request,{wall=()=>Date.now(),monotonic=()=>performance.now()}={}){
		if(typeof request!=='function')fail();let epoch=0,busy=false,catalog=null,bindings=null,lastCode=null,pendingPassword=null,featureTarget=0n,featureUntil=0,preparedExpected=null;
		function wipeCode(){if(lastCode)lastCode.fill(0);lastCode=null;}
		function invalidate(){++epoch;if(pendingPassword)pendingPassword.fill(0);pendingPassword=null;featureTarget=0n;featureUntil=0;preparedExpected=null;catalog=bindings=null;wipeCode();if(typeof request.abort==='function')request.abort();}
		function current(e){if(e!==epoch)fail();}
		async function send(e,path,body,min,max=min){
			let data;try{current(e);data=await request(path,body);current(e);if(!(data instanceof Uint8Array)||data.length<min||data.length>max)fail();return data;}catch(error){if(data instanceof Uint8Array)data.fill(0);throw error;}finally{body.fill(0);}
		}
		async function refresh(){
			if(busy||featureTarget)return null;busy=true;catalog=bindings=null;wipeCode();const e=epoch;
			try{const data=await send(e,prefix+'list',new Uint8Array(0),12,maxList);try{catalog=decodeList(data);return catalog;}finally{data.fill(0);}}catch{return null;}finally{busy=false;}
		}
		async function refreshBindings(){
			if(busy||featureTarget||!catalog)return null;busy=true;bindings=null;wipeCode();const e=epoch;
			try{const data=await send(e,prefix+'bindings',new Uint8Array(0),38,maxBindings);try{bindings=decodeBindings(data,catalog);return bindings;}finally{data.fill(0);}}catch{return null;}finally{busy=false;}
		}
		function validPassword(b){return b instanceof Uint8Array&&b.length>=8&&b.length<=128;}
		// 応答を準備時に固定したID・方式・桁数に照合する。機密バイト列は呼出し側で消去する。
		function decodeReply(reply,expected){
			const id=view(reply).getBigUint64(0,true),digits=reply[8];if(reply.length!==9+digits||![0,6,8].includes(digits))fail();
			if(expected.kind==='register'){if(!validId(id)||digits)fail();return {status:'saved',id};}
			if(expected.kind==='read'){
				if(id!==expected.id||digits!==expected.digits||!reply.subarray(9).every(x=>x>=48&&x<=57))fail();lastCode=reply.slice(9);return {status:'code',code:lastCode,mode:expected.mode};
			}
			if(id||digits)fail();return {status:expected.kind==='physical'?'physical-ready':'saved'};
		}
		// 成功応答が不明ならcommitを再送しない。事前失敗時だけ既知の予約を取消する。
		async function operate(body,password,expected,{maxPrepareMs=null,prepareOnly=false}={}){
			let target=0n,dispatched=false;const e=epoch;
			if(busy||featureTarget||!validPassword(password)){body.fill(0);if(password instanceof Uint8Array)password.fill(0);return {status:'denied'};}
			busy=true;pendingPassword=password;wipeCode();catalog=bindings=null;
			try{
				const start=monotonic(),prepared=await send(e,prefix+'prepare',body,8);try{target=view(prepared).getBigUint64(0,true);}finally{prepared.fill(0);}if(!validId(target))fail();
				const elapsed=monotonic()-start;if(maxPrepareMs!==null&&(!Number.isFinite(elapsed)||elapsed<0||elapsed>maxPrepareMs))fail();
				const challenge=await send(e,prefix+'auth-begin',idFrame(target),4);
				try{if(!view(challenge).getUint32(0,true))fail();const auth=new Uint8Array(4+password.length);auth.set(challenge);auth.set(password,4);password.fill(0);await send(e,'/api/v1/owner-authenticate',auth,0);}finally{challenge.fill(0);}
				current(e);if(prepareOnly){const age=monotonic()-start;if(!Number.isFinite(age)||age<0||age>=30000)fail();featureTarget=target;featureUntil=start+30000;preparedExpected=expected;return {status:'prepared'};}dispatched=true;const reply=await send(e,prefix+'commit',idFrame(target),9,17);
				try{return decodeReply(reply,expected);}finally{reply.fill(0);}
			}catch{
				if(!dispatched&&target&&e===epoch){try{await send(e,prefix+'cancel',idFrame(target),0);}catch{}}
				return {status:dispatched?'unknown':'denied'};
			}finally{password.fill(0);if(pendingPassword===password)pendingPassword=null;body.fill(0);busy=false;}
		}
		function reject(password,record){if(password instanceof Uint8Array)password.fill(0);if(record?.secret instanceof Uint8Array)record.secret.fill(0);return Promise.resolve({status:'denied'});}
		function register(record,password,confirmed){
			if(busy||confirmed!==true||!catalog||!validGeneration(catalog.generation))return reject(password,record);
			let encoded,body;try{encoded=importer.encodeRegistration(record);body=new Uint8Array(677);body[0]=1;view(body).setUint32(1,catalog.generation,true);body.set(encoded,5);return operate(body,password,{kind:'register'});}catch{if(body)body.fill(0);return reject(password,record);}finally{if(encoded)encoded.fill(0);if(record?.secret instanceof Uint8Array)record.secret.fill(0);}
		}
		function remove(row,password,confirmed){
			if(busy||confirmed!==true||!catalog?.rows.includes(row))return reject(password);
			const b=new Uint8Array(13);b[0]=2;view(b).setUint32(1,catalog.generation,true);view(b).setBigUint64(5,row.id,true);return operate(b,password,{kind:'delete'});
		}
		// 対象世代と固定IDを変更内容・明示確認に拘束する。シードは受け取らない。
		function changePolicy(row,policy,password,confirmed){
			if(busy||confirmed!==true||!catalog?.rows.includes(row))return reject(password);
			let p;try{p=importer.validatePolicy(policy);}catch{return reject(password);}
			const b=new Uint8Array(17);b[0]=10;view(b).setUint32(1,catalog.generation,true);view(b).setBigUint64(5,row.id,true);b.set([p.enabled,p.fresh,p.physical,1],13);return operate(b,password,{kind:'policy'});
		}
		// 追加再認証は選択項目だけに許可し、コードを返さない。
		function authorizePhysical(row,password,confirmed){
			if(busy||confirmed!==true||!catalog?.rows.includes(row)||row.exhausted||!canOutput(row,4)||!(importer.validatePolicy(row.policy).fresh&4))return reject(password);
			const b=new Uint8Array(9);b[0]=11;view(b).setBigUint64(1,row.id,true);return operate(b,password,{kind:'physical'});
		}
		function setBinding(layer,key,row,password,confirmed){
			if(busy||confirmed!==true||!catalog||!bindings||bindings.generation!==catalog.generation||!Number.isInteger(layer)||layer<0||layer>=bindings.layers||!Number.isInteger(key)||key<0||key>=bindings.keys||!(bindings.allowed&(1n<<BigInt(key)))||(row!==null&&(!catalog.rows.includes(row)||!canOutput(row,4))))return reject(password);
			const id=row===null?0n:row.id,old=bindings.entries.find(e=>e.layer===layer&&e.key===key);
			if((old?.id||0n)===id||(!old&&bindings.entries.length>=bindings.capacity))return reject(password);
			const b=new Uint8Array(15);b[0]=6;view(b).setUint32(1,bindings.generation,true);view(b).setBigUint64(5,id,true);b[13]=layer;b[14]=key;return operate(b,password,{kind:'binding'});
		}
		// 解除の確定は本体での新規物理承認後に明示的に行う。
		function prepareFeature(password){return operate(new Uint8Array([7]),password,{kind:'feature'},{prepareOnly:true});}
		async function finishPrepared(kind,confirmed){
			if(busy||!featureTarget||preparedExpected?.kind!==kind||confirmed!==true)return {status:'denied'};
			const target=featureTarget,until=featureUntil,e=epoch,expected=preparedExpected;featureTarget=0n;featureUntil=0;preparedExpected=null;busy=true;
			let dispatched=false;try{
				const now=monotonic();if(!Number.isFinite(now)||now<until-30000||now>=until){await send(e,prefix+'cancel',idFrame(target),0);return {status:'denied'};}
				dispatched=true;const reply=await send(e,prefix+'commit',idFrame(target),9,kind==='read'?17:9);try{return decodeReply(reply,expected);}finally{reply.fill(0);}
			}catch{return {status:dispatched?'unknown':'denied'};}finally{busy=false;}
		}
		function finishFeature(confirmed){return finishPrepared('feature',confirmed);}
		function finishRead(confirmed){return finishPrepared('read',confirmed);}
		async function cancelPrepared(kind){
			if(busy||!featureTarget||preparedExpected?.kind!==kind)return false;const target=featureTarget,e=epoch;featureTarget=0n;featureUntil=0;preparedExpected=null;busy=true;
			try{await send(e,prefix+'cancel',idFrame(target),0);return true;}catch{return false;}finally{busy=false;}
		}
		function cancelFeature(){return cancelPrepared('feature');}
		function cancelRead(){return cancelPrepared('read');}
		async function featureState(lock=false){
			if(busy||(!lock&&featureTarget))return null;busy=true;wipeCode();const e=epoch;
			if(lock){featureTarget=0n;featureUntil=0;preparedExpected=null;catalog=bindings=null;}
			try{const b=await send(e,prefix+(lock?'feature-lock':'feature-status'),new Uint8Array(0),1);try{if(b[0]>2||(lock&&b[0]===2))fail();return b[0];}finally{b.fill(0);}}catch{return null;}finally{busy=false;}
		}
		function synchronize(password,confirmed){
			if(busy||confirmed!==true)return reject(password);const utc=wall();if(!Number.isSafeInteger(utc)||utc<0)return reject(password);
			const b=new Uint8Array(13);b[0]=3;view(b).setBigUint64(1,BigInt(utc),true);view(b).setUint32(9,1000,true);return operate(b,password,{kind:'sync'},{maxPrepareMs:1000});
		}
		function read(row,mode,password,confirmed){
			if(busy||confirmed!==true||!catalog?.rows.includes(row)||row.exhausted||!['display','copy'].includes(mode)||!canOutput(row,mode==='display'?1:2))return reject(password);
			const physical=!!(importer.validatePolicy(row.policy).physical&(mode==='display'?1:2));
			const b=new Uint8Array(9);b[0]=(mode==='display'?4:5)+(physical?4:0);view(b).setBigUint64(1,row.id,true);return operate(b,password,{kind:'read',id:row.id,digits:row.digits,mode},{prepareOnly:physical});
		}
		return Object.freeze({refresh,refreshBindings,setBinding,register,remove,changePolicy,authorizePhysical,synchronize,read,finishRead,cancelRead,invalidate,wipeCode,prepareFeature,finishFeature,cancelFeature,featureState});
	}
	return Object.freeze({createHttpRequest,createClient,decodeList,decodeBindings,canOutput});
})();
if(typeof module!=='undefined'&&module.exports){module.exports=KeyCoreOathManager;}
// Secure Manager内でのみ使うOATH画面。状態管理は本体の権限判定を代替しない。
function mountOathManager(root,client,{clipboard=globalThis.navigator?.clipboard}={}){
	const importer=typeof module!=='undefined'&&module.exports?require('./oath-import.js'):KeyCoreOathImport;
	const manager=typeof module!=='undefined'&&module.exports?require('./manager-oath.js'):KeyCoreOathManager;
	const qr=typeof module!=='undefined'&&module.exports?require('./oath-qr.js'):KeyCoreOathQr;
	const doc=root.ownerDocument,el=(tag,text='')=>{const e=doc.createElement(tag);e.textContent=text;return e;};
	const button=text=>{const e=el('button',text);e.type='button';return e;};
	const input=(type,label)=>{const e=el('input');e.type=type;e.setAttribute('aria-label',label);e.autocomplete='off';return e;};
	const select=(label,values)=>{const e=el('select');e.setAttribute('aria-label',label);for(const v of values){const o=el('option',v);o.value=v;e.append(o);}e.value=values[0]||'';return e;};
	const label=(text,node)=>{const e=el('label',text+' ');e.append(node);return e;};
	const section=el('section'),status=el('p','未取得'),catalogInfo=el('p'),rows=select('登録済み認証情報',[]),details=el('p'),code=el('pre');
	const password=input('password','操作別再認証用パスフレーズ'),secret=input('password','Base32またはotpauth URI'),issuer=input('text','サービス名'),account=input('text','アカウント名');
	const type=select('方式',['totp','hotp']),algorithm=select('ハッシュ',['SHA1','SHA256','SHA512']),digits=select('桁数',['6','8']),period=input('number','TOTP周期（秒）'),counter=input('text','HOTP初期カウンター');
	const modes=['画面表示','コピー','物理キーHID','Manager HID'],outputChecks=modes.map(name=>input('checkbox','許可: '+name));
	const freshChecks=modes.map(name=>input('checkbox','追加再認証: '+name)),physicalChecks=modes.map(name=>input('checkbox','追加物理承認: '+name));
	const editOutputs=modes.map(name=>input('checkbox','変更後の許可: '+name)),editFresh=modes.map(name=>input('checkbox','変更後の追加再認証: '+name)),editPhysical=modes.map(name=>input('checkbox','変更後の追加物理承認: '+name));
	const confirmPolicy=input('checkbox','認可条件の変更内容を確認'),changePolicy=button('認可条件を変更'),physicalAuth=button('物理キー出力を再認証'),codeCommit=button('物理承認後にコード取得'),codeCancel=button('コード取得を取消');
	for(const e of outputChecks)e.checked=true;
	const image=input('file','QR画像'),preview=button('登録候補を確認'),candidateInfo=el('p'),confirmRegister=input('checkbox','登録内容を確認'),confirmDelete=input('checkbox','削除対象を確認');
	const refresh=button('一覧を取得'),register=button('この内容を登録'),discard=button('登録候補を破棄'),remove=button('選択項目を削除'),sync=button('PC時刻を同期'),show=button('コード表示'),getCopy=button('コピー用コード取得'),copy=button('クリップボードにコピー');
	const bindingRefresh=button('キー割当一覧を取得'),position=select('物理キー割当位置',[]),bindingInfo=el('p'),confirmBinding=input('checkbox','キー割当変更を確認'),bind=button('選択項目を割当'),unbind=button('キー割当を解除');
	const featureInfo=el('p','解除状態: 未確認'),featureRefresh=button('解除状態を取得'),featurePrepare=button('物理OTP解除を準備'),featureCommit=button('物理承認後に解除'),featureCancel=button('解除準備を取消'),featureLock=button('物理OTPをロック');
	status.setAttribute('role','status');password.maxLength=128;secret.maxLength=4096;issuer.maxLength=account.maxLength=256;period.min='15';period.max='120';period.value='30';counter.maxLength=20;counter.value='0';image.accept='image/png,image/jpeg,image/webp';
	let active=true,busy=false,epoch=0,catalog=null,bindings=null,positions=new Map(),candidate=null,previewTimer=null,codeTimer=null,copyBytes=null,pendingPassword=null,previewUntil=0,codeUntil=0,featureState=null,featurePrepared=false,codePrepared=false;
	const selected=()=>catalog?.rows.find(r=>r.id.toString()===rows.value)||null;
	function clearCode(){if(codeTimer!==null)clearTimeout(codeTimer);codeTimer=null;codeUntil=0;if(copyBytes)copyBytes.fill(0);copyBytes=null;client.wipeCode();code.textContent='';}
	function clearCandidate(preserveInput=false){if(previewTimer!==null)clearTimeout(previewTimer);previewTimer=null;previewUntil=0;if(candidate?.secret)candidate.secret.fill(0);candidate=null;if(!preserveInput)secret.value='';image.value='';candidateInfo.textContent='';confirmRegister.checked=false;}
	function clearBindings(){bindings=null;positions.clear();position.replaceChildren();position.value='';bindingInfo.textContent='';confirmBinding.checked=false;}
	function clearCatalog(){clearBindings();catalog=null;rows.replaceChildren();rows.value='';catalogInfo.textContent=details.textContent='';confirmDelete.checked=confirmPolicy.checked=false;}
	const selectedPosition=()=>positions.get(position.value)||null;
	function selectBinding(){confirmBinding.checked=false;const p=selectedPosition();bindingInfo.textContent=p?(p.id?'現在の割当: '+(catalog.rows.find(r=>r.id===p.id)?.account||''):'未割当')+' / L'+p.layer+' Key'+p.key:'';controls();}
	function drawBindings(value){
		clearBindings();if(!value||!catalog||value.generation!==catalog.generation)return;
		bindings=value;const existing=new Map(value.entries.map(e=>[e.layer*64+e.key,e.id]));
		for(let l=0;l<value.layers;++l)for(let k=0;k<value.keys;++k){if(!(value.allowed&(1n<<BigInt(k))))continue;const id=existing.get(l*64+k)||0n,r=catalog.rows.find(row=>row.id===id),v=l+':'+k,o=el('option','L'+l+' Key'+k+(r?' — '+(r.issuer?r.issuer+' / ':'')+r.account:''));o.value=v;positions.set(v,{layer:l,key:k,id});position.append(o);}
		position.value=positions.keys().next().value||'';selectBinding();
	}
	function drawFeature(value){featureState=value;featureInfo.textContent='解除状態（最終確認）: '+(['無効','ロック中','解除済み（入力条件は別途必要）'][value]||'未確認');}
	function controls(){
		const locked=!active||busy||featurePrepared||codePrepared,row=selected();
		for(const e of [refresh,password,secret,issuer,account,type,algorithm,digits,image,preview,sync,...outputChecks])e.disabled=locked;
		for(let i=0;i<modes.length;++i){freshChecks[i].disabled=physicalChecks[i].disabled=locked||!outputChecks[i].checked;editOutputs[i].disabled=locked||!row||typeof client.changePolicy!=='function';editFresh[i].disabled=editPhysical[i].disabled=editOutputs[i].disabled||!editOutputs[i].checked;}
		confirmPolicy.disabled=locked||!row||typeof client.changePolicy!=='function';changePolicy.disabled=confirmPolicy.disabled||!confirmPolicy.checked;
		physicalAuth.disabled=locked||!row||row.exhausted||!manager.canOutput(row,4)||!(importer.validatePolicy(row.policy).fresh&4)||featureState!==2||typeof client.authorizePhysical!=='function';
		codeCommit.disabled=codeCancel.disabled=!active||busy||!codePrepared;
		period.disabled=locked||type.value!=='totp';counter.disabled=locked||type.value!=='hotp';rows.disabled=locked||!catalog;
		confirmRegister.disabled=locked||!candidate||!catalog;register.disabled=confirmRegister.disabled||!confirmRegister.checked;discard.disabled=locked||!candidate;
		confirmDelete.disabled=locked||!row;remove.disabled=confirmDelete.disabled||!confirmDelete.checked;
		const p=selectedPosition();bindingRefresh.disabled=locked||!catalog||typeof client.refreshBindings!=='function';position.disabled=locked||!bindings||!p;
		confirmBinding.disabled=position.disabled;bind.disabled=position.disabled||!confirmBinding.checked||!row||!manager.canOutput(row,4)||p.id===row.id||(!p.id&&bindings.entries.length>=bindings.capacity);unbind.disabled=position.disabled||!confirmBinding.checked||!p.id;
		const featureLocked=!active||busy||codePrepared||typeof client.featureState!=='function';
		featureRefresh.disabled=featureLocked||featurePrepared;featurePrepare.disabled=featureLocked||featurePrepared||typeof client.prepareFeature!=='function'||!(featureState===1||featureState===2);featureCommit.disabled=featureLocked||!featurePrepared;featureCancel.disabled=featureCommit.disabled;featureLock.disabled=featureLocked;
		show.disabled=locked||!row||row.exhausted||!manager.canOutput(row,1);getCopy.disabled=locked||!row||row.exhausted||!manager.canOutput(row,2)||typeof clipboard?.writeText!=='function';copy.disabled=locked||!copyBytes||typeof clipboard?.writeText!=='function';
	}
	function reset(){++epoch;client.invalidate();if(pendingPassword)pendingPassword.fill(0);featurePrepared=codePrepared=false;drawFeature(null);clearCode();clearCandidate();clearCatalog();password.value=issuer.value=account.value='';controls();}
	function draw(value){clearCatalog();catalog=value;if(!value)return;catalogInfo.textContent='登録済み '+value.rows.length+' 件';for(const r of value.rows){const o=el('option',(r.issuer?r.issuer+' / ':'')+r.account+' ('+r.type.toUpperCase()+')');o.value=r.id.toString();rows.append(o);}rows.value=value.rows.length?value.rows[0].id.toString():'';selectRow();}
	function selectRow(){clearCode();confirmDelete.checked=confirmBinding.checked=confirmPolicy.checked=false;const r=selected();const p=importer.validatePolicy(r?.policy);for(let i=0;i<modes.length;++i){editOutputs[i].checked=!!(p.enabled&(1<<i));editFresh[i].checked=!!(p.fresh&(1<<i));editPhysical[i].checked=!!(p.physical&(1<<i));}details.textContent=r?(r.issuer?r.issuer+' / ':'')+r.account+' / '+r.type.toUpperCase()+' / '+r.algorithm+' / '+r.digits+'桁'+(r.exhausted?' / カウンター枯渇':'')+' / '+policyText(importer.validatePolicy(r.policy)):'';controls();}
	function policyText(p){return '許可: '+(modes.filter((_,i)=>p.enabled&(1<<i)).join('、')||'なし')+' / 追加再認証: '+(modes.filter((_,i)=>p.fresh&(1<<i)).join('、')||'なし')+' / 追加物理承認: '+(modes.filter((_,i)=>p.physical&(1<<i)).join('、')||'なし');}
	function readPolicy(enabled,fresh,physical){const mask=a=>a.reduce((m,e,i)=>m|(e.checked?1<<i:0),0),allowed=mask(enabled);return importer.validatePolicy({enabled:allowed,fresh:mask(fresh)&allowed,physical:mask(physical)&allowed});}
	function keepCandidate(record){
		let checked;try{record.policy=readPolicy(outputChecks,freshChecks,physicalChecks);checked=importer.encodeRegistration(record);}catch(error){record.secret.fill(0);throw error;}finally{if(checked)checked.fill(0);}
		candidate=record;candidateInfo.textContent=(record.issuer?record.issuer+' / ':'')+record.account+' / '+record.type.toUpperCase()+' / '+record.algorithm+' / '+record.digits+'桁 / '+(record.type==='totp'?record.period+'秒':'初期カウンター '+record.counter.toString())+' / '+policyText(record.policy);
		previewUntil=performance.now()+30000;previewTimer=setTimeout(()=>{clearCandidate();controls();},30000);
	}
	function manual(text){
		if(text.startsWith('otpauth://'))return importer.parseUri(text);
		const hot=type.value==='hotp';if(hot&&!/^(0|[1-9][0-9]{0,19})$/.test(counter.value))throw Error('invalid counter');
		return {type:type.value,issuer:issuer.value,account:account.value,algorithm:algorithm.value,digits:Number(digits.value),period:hot?null:Number(period.value),counter:hot?BigInt(counter.value):null,secret:importer.decodeBase32(text)};
	}
	// 呼出し先の例外や画面終了でも、この画面が所有する入力バイト列を消去する。
	async function withPassword(fn){const b=new TextEncoder().encode(password.value);password.value='';pendingPassword=b;try{return await fn(b);}finally{b.fill(0);if(pendingPassword===b)pendingPassword=null;}}
	async function run(fn){if(!active||busy)return;busy=true;const e=epoch;controls();try{await fn(e);}catch{if(active&&e===epoch)status.textContent='操作できませんでした。自動再送は行いません。';}finally{busy=false;if(active)controls();}}
	function valid(e){return active&&e===epoch;}
	function showResult(result){
		if(result.status==='prepared'){codePrepared=true;status.textContent='本体で新規物理承認を行い、30秒の予約期限内にコード取得を確定してください。';return;}
		if(result.status==='unknown'){status.textContent='結果不明です。再送せず一覧を取得して確認してください。HOTPカウンターは既に進んでいる可能性があります。';return;}
		if(result.status==='physical-ready'){status.textContent='再認証完了。準備開始から30秒以内に出力先を確認し、対象の割当キーを新規押下・解放してください。自動出力は行いません。';return;}
		if(result.status==='saved'){status.textContent='操作完了。一覧を再取得してください。';return;}
		if(result.status!=='code'){status.textContent='操作は拒否されました。一覧を再取得してください。';return;}
		if(result.mode==='display'){try{code.textContent=new TextDecoder().decode(result.code);}finally{result.code.fill(0);client.wipeCode();}status.textContent='コード表示中。5秒後に消去します。';}
		else{copyBytes=result.code;status.textContent='5秒以内に「クリップボードにコピー」を押してください。';}
		codeUntil=performance.now()+5000;codeTimer=setTimeout(()=>{clearCode();controls();},5000);
	}
	async function operate(fn){return run(async e=>{clearCode();drawFeature(null);const result=await withPassword(fn);if(!valid(e)){if(result.code)result.code.fill(0);return;}clearCatalog();clearCandidate();showResult(result);});}
	codeCommit.onclick=()=>{if(codeCommit.disabled)return;return run(async e=>{codePrepared=false;const result=await client.finishRead(true);if(!valid(e)){if(result.code)result.code.fill(0);return;}showResult(result);});};
	codeCancel.onclick=()=>{if(codeCancel.disabled)return;return run(async e=>{codePrepared=false;const ok=await client.cancelRead();if(valid(e))status.textContent=ok?'コード取得を取り消しました。':'取消結果不明。自動再送しません。';});};
	changePolicy.onclick=()=>{if(changePolicy.disabled)return;const row=selected(),policy=readPolicy(editOutputs,editFresh,editPhysical);return operate(p=>client.changePolicy(row,policy,p,true));};
	physicalAuth.onclick=()=>{if(physicalAuth.disabled)return;const row=selected();return operate(p=>client.authorizePhysical(row,p,true));};
	featureRefresh.onclick=()=>{if(featureRefresh.disabled)return;return run(async e=>{clearCode();drawFeature(null);const value=await client.featureState();if(valid(e))drawFeature(value);});};
	featurePrepare.onclick=()=>{if(featurePrepare.disabled)return;return run(async e=>{clearCode();clearCandidate();clearCatalog();drawFeature(null);const result=await withPassword(p=>client.prepareFeature(p));if(!valid(e))return;featurePrepared=result.status==='prepared';status.textContent=featurePrepared?'本体で新規物理承認を行い、30秒の予約期限内に解除を確定してください。':'解除準備は拒否されました。';});};
	featureCommit.onclick=()=>{if(featureCommit.disabled)return;return run(async e=>{featurePrepared=false;const result=await client.finishFeature(true);if(!valid(e))return;status.textContent=result.status==='saved'?'解除応答を確認しました。':'解除結果を確認できません。自動再送しません。';const value=await client.featureState();if(valid(e))drawFeature(value);});};
	featureCancel.onclick=()=>{if(featureCancel.disabled)return;return run(async e=>{featurePrepared=false;const ok=await client.cancelFeature();if(valid(e))status.textContent=ok?'解除準備を取り消しました。':'取消結果不明。必要なら手動ロックしてください。';});};
	featureLock.onclick=()=>{if(featureLock.disabled)return;return run(async e=>{featurePrepared=false;drawFeature(null);clearCode();clearCatalog();clearCandidate();password.value='';const value=await client.featureState(true);if(valid(e)){drawFeature(value);status.textContent=value===null?'ロック結果不明。本体の状態を確認してください。':'物理OTPをロックしました。';}});};
	refresh.onclick=()=>run(async e=>{clearCode();clearCandidate();const value=await client.refresh();if(!valid(e))return;draw(value);status.textContent=value?'一覧取得完了。':'取得できません。所有者ログインと保存庫解除を確認してください。';});
	bindingRefresh.onclick=()=>{if(bindingRefresh.disabled)return;return run(async e=>{clearCode();clearBindings();const value=await client.refreshBindings();if(!valid(e))return;drawBindings(value);status.textContent=bindings?'キー割当一覧取得完了。':'割当一覧を取得できません。登録一覧を再取得してください。';});};
	bind.onclick=()=>{if(bind.disabled)return;const p=selectedPosition(),r=selected();return operate(pw=>client.setBinding(p.layer,p.key,r,pw,true));};
	unbind.onclick=()=>{if(unbind.disabled)return;const p=selectedPosition();return operate(pw=>client.setBinding(p.layer,p.key,null,pw,true));};
	preview.onclick=()=>run(async()=>{const text=secret.value;clearCode();clearCandidate();keepCandidate(manual(text));status.textContent='登録候補を確認してください。シードは表示しません。';});
	async function readQr(blob){return run(async e=>{clearCode();clearCandidate();const record=await qr.readImage(blob,{alive:()=>valid(e)});if(!valid(e)){record.secret.fill(0);return;}keepCandidate(record);status.textContent='QR登録候補を確認してください。';});}
	image.onchange=()=>{const blob=image.files?.[0];image.value='';if(blob)return readQr(blob);};
	secret.onpaste=e=>{if(!Array.from(e.clipboardData?.items||[]).some(item=>item.kind==='file'&&String(item.type).startsWith('image/')))return;e.preventDefault();if(!active||busy)return;try{return readQr(qr.clipboardImage(e.clipboardData));}catch{status.textContent='未対応または不正な画像です。';}};
	discard.onclick=()=>{if(!busy){clearCandidate();controls();}};
	register.onclick=()=>{if(register.disabled)return;if(performance.now()>=previewUntil){clearCandidate();controls();return;}const record=candidate;candidate=null;clearCandidate();return operate(async p=>{try{return await client.register(record,p,true);}finally{record.secret.fill(0);}});};
	remove.onclick=()=>{if(remove.disabled)return;const r=selected();return operate(p=>client.remove(r,p,true));};
	sync.onclick=()=>{if(!sync.disabled)return operate(p=>client.synchronize(p,true));};
	show.onclick=()=>{if(show.disabled)return;const r=selected();return operate(p=>client.read(r,'display',p,true));};
	getCopy.onclick=()=>{if(getCopy.disabled)return;const r=selected();return operate(p=>client.read(r,'copy',p,true));};
	copy.onclick=async()=>{if(copy.disabled)return;if(performance.now()>=codeUntil){clearCode();controls();return;}const e=epoch;let pending;try{pending=clipboard.writeText(new TextDecoder().decode(copyBytes));}catch{clearCode();controls();status.textContent='コピーできませんでした。';return;}clearCode();controls();try{await pending;if(valid(e))status.textContent='コピーしました。クリップボード履歴に残る場合があります。';}catch{if(valid(e))status.textContent='コピーできませんでした。';}};
	for(const e of [...outputChecks,...freshChecks,...physicalChecks])e.onchange=()=>{clearCandidate();controls();};
	for(const e of [...editOutputs,...editFresh,...editPhysical])e.onchange=()=>{confirmPolicy.checked=false;controls();};
	confirmPolicy.onchange=controls;
	// 確認後に入力条件を変更した場合は旧候補を破棄し、新しい入力は保持する。
	function editCandidate(){const hadCandidate=!!candidate;clearCandidate(true);if(hadCandidate)status.textContent='入力条件が変更されたため候補を破棄しました。再確認してください。';controls();}
	for(const e of [secret,issuer,account,type,algorithm,digits,period,counter])e.oninput=e.onchange=editCandidate;
	rows.onchange=selectRow;position.onchange=selectBinding;confirmRegister.onchange=confirmDelete.onchange=confirmBinding.onchange=controls;
	section.append(el('h2','TOTP / HOTP'),el('p','所有者ログイン・保存庫解除・操作別再認証が必要です。シードの再出力はできません。HOTPは応答消失時もカウンターが進む場合があります。'),label('再認証用パスフレーズ',password),refresh,catalogInfo,rows,details,label('選択項目の削除を確認しました',confirmDelete),remove,sync,show,getCopy,codeCommit,codeCancel,copy,code,el('h3','選択項目の認可条件'),el('p','必須認証は変更できません。物理キーHIDの追加再認証を設定した項目は、解除状態を確認してから「物理キー出力を再認証」を実行してください。'),...modes.flatMap((name,i)=>[label(name,editOutputs[i]),label('追加再認証',editFresh[i]),label('追加物理承認',editPhysical[i])]),label('認可条件の変更内容を確認しました',confirmPolicy),changePolicy,el('h3','物理OTP解除'),featureInfo,featureRefresh,featurePrepare,featureCommit,featureCancel,featureLock,physicalAuth,el('p','解除は本体の用途限定設定と新規物理承認が必要です。表示は取得時点の状態です。'),el('h3','物理キー割当'),el('p','L/Keyは機器のレイヤー番号と物理キー番号です。変更には再認証と機器での物理承認が必要です。'),bindingRefresh,label('割当位置',position),bindingInfo,label('キー割当変更を確認しました',confirmBinding),bind,unbind,el('h3','新規登録'),label('Base32 / otpauth URI（またはQR画像を貼付）',secret),label('QR画像',image),label('サービス名（Base32入力時）',issuer),label('アカウント名（Base32入力時）',account),label('方式',type),label('ハッシュ',algorithm),label('桁数',digits),label('周期',period),label('初期カウンター',counter),el('p','出力許可（必須認証は変更できません）'),...modes.flatMap((name,i)=>[label(name,outputChecks[i]),label('追加再認証',freshChecks[i]),label('追加物理承認',physicalChecks[i])]),preview,candidateInfo,label('登録内容を確認しました',confirmRegister),register,discard,status);
	root.replaceChildren(section);controls();
	return {reset,clear(){reset();active=false;controls();root.replaceChildren();}};
}
if(typeof module!=='undefined'&&module.exports){module.exports={mountOathManager};}
// 個体認証済みHTTPSのManager画面だけで構築する。外部通信・リダイレクト・再送を禁止する。
function createPasskeyHttpRequest(csrf,ownerAuth=false){
	if(globalThis.location?.protocol!=='https:'||!globalThis.isSecureContext||typeof csrf!=='string'||!/^[0-9a-f]{32}$/.test(csrf)){throw Error('Secure Manager required');}
	const paths=new Set(['cm-authenticate','open','read','delete-prepare','delete-auth-begin','delete-commit','delete-cancel'].map(x=>'/api/v1/passkeys-'+x));
	let pending=null;
	async function request(path,body){
		const reauth=ownerAuth&&path==='/api/v1/owner-authenticate';
		if(pending||!(body instanceof Uint8Array)||(reauth?(body.length<5||body.length>132):(!paths.has(path)||body.length>63))){throw Error('Invalid request');}
		const controller=new AbortController();pending=controller;
		const timer=setTimeout(()=>controller.abort(),5000);
		try{
			const transfer=fetch(path,{method:'POST',headers:{'Content-Type':'application/octet-stream','X-KeyCore-CSRF':csrf},body,credentials:'same-origin',mode:'same-origin',cache:'no-store',redirect:'error',referrerPolicy:'same-origin',signal:controller.signal});
			// Fetch が BufferSource を取り込んだ直後に画面所有の平文を捨てる。
			if(reauth||path==='/api/v1/passkeys-cm-authenticate'){body.fill(0);}
			const response=await transfer;
			if(controller.signal.aborted||response.status!==200||response.headers.get('Content-Type')!=='application/octet-stream'){throw Error('Unavailable');}
			const length=response.headers.get('Content-Length');
			if(!length||!/^(0|[1-9][0-9]{0,3})$/.test(length)||Number(length)>1032){throw Error('Invalid response');}
			const data=new Uint8Array(await response.arrayBuffer());
			if(controller.signal.aborted||data.length!==Number(length)){data.fill(0);throw Error('Invalid response');}
			return data;
		}finally{clearTimeout(timer);pending=null;}
	}
	request.abort=()=>{if(pending){pending.abort();}};
	return request;
}
// Secureの認証済み通信層へ接続する。認証情報の保存は行わない。
function createPasskeyManager(request, reauthenticate, approvePhysical){
	if([request,reauthenticate,approvePhysical].some(x=>typeof x!=='function')){throw Error('Invalid passkey manager configuration');}
	const prefix='/api/v1/passkeys-',fields=['rp','service','account','name'],decoder=new TextDecoder('utf-8',{fatal:true,ignoreBOM:true});
	let epoch=0,busy=false,snapshot=null,pendingPin=null;
	function current(e){if(e!==epoch){throw Error('Stale session');}}
	function frame(id,index=null,confirm=false){
		if(typeof id!=='bigint'||id<=0n||id>0xffffffffffffffffn){throw Error('Invalid view or target');}
		const b=new Uint8Array(index===null?8:confirm?13:12),v=new DataView(b.buffer);
		v.setBigUint64(0,id,true);
		if(index!==null){if(!Number.isInteger(index)||index<0||index>=1024){throw Error('Invalid index');}v.setUint32(8,index,true);}
		if(confirm){b[12]=1;}
		return b;
	}
	async function send(e,path,body,min,max=min){
		current(e);
		let b;
		try{
			b=await request(prefix+path,body);
			current(e);
			if(!(b instanceof Uint8Array)||b.length<min||b.length>max){throw Error('Invalid response');}
			return b;
		}catch(error){if(b instanceof Uint8Array)b.fill(0);throw error;}
		finally{body.fill(0);}
	}
	async function readValue(e,path,body,min,max,decode){
		const b=await send(e,path,body,min,max);
		try{current(e);return decode(b);}finally{b.fill(0);}
	}
	function number(b){return new DataView(b.buffer,b.byteOffset,b.byteLength);}
	function row(b,index){
		const v=number(b),result={index};let at=0;
		for(const key of fields){
			if(at+2>b.length){throw Error('Invalid row');}
			const len=v.getUint16(at,true);at+=2;
			if(len>256||(key==='rp'&&(!len||len>253))||at+len>b.length){throw Error('Invalid row');}
			const value=decoder.decode(b.subarray(at,at+len));at+=len;
			if(/[\u0000-\u001f\u007f]/.test(value)){throw Error('Invalid row');}
			result[key]=value;
		}
		if(at!==b.length){throw Error('Invalid row');}
		return Object.freeze(result);
	}
	async function load(e){
		const [view,existing,remaining]=await readValue(e,'open',new Uint8Array(0),16,16,data=>{
			const b=number(data);
			return [b.getBigUint64(0,true),b.getUint32(8,true),b.getUint32(12,true)];
		});
		if(!view||existing>1024){throw Error('Invalid catalog');}
		const rows=[];
		for(let i=0;i<existing;i++){rows.push(await readValue(e,'read',frame(view,i),8,1032,b=>row(b,i)));}
		current(e);snapshot=Object.freeze({view,existing,remaining,rows:Object.freeze(rows)});return snapshot;
	}
	async function refresh(){
		if(busy){return null;}
		busy=true;snapshot=null;const e=epoch;
		try{return await load(e);}
		catch(_){return null;}
		finally{busy=false;}
	}
	function invalidate(){++epoch;snapshot=null;if(pendingPin){pendingPin.fill(0);pendingPin=null;}if(typeof request.abort==='function'){request.abort();}}
	async function authenticate(pin){
		if(busy||typeof pin!=='string'){return false;}
		const bytes=new TextEncoder().encode(pin);
		try{
			if(!bytes.length||bytes.length>63||pin.includes('\0')||decoder.decode(bytes)!==pin){return false;}
			pin='';busy=true;snapshot=null;pendingPin=bytes;const e=++epoch;
			try{await send(e,'cm-authenticate',bytes,0);return true;}
			catch(_){return false;}
			finally{busy=false;}
		}finally{bytes.fill(0);if(pendingPin===bytes){pendingPin=null;}}
	}
	async function remove(selected,confirmed){
		if(busy||confirmed!==true||!snapshot||!snapshot.rows.includes(selected)){return {status:'denied',catalog:null};}
		busy=true;const e=epoch,view=snapshot.view;snapshot=null;
		let target=0n,dispatched=false;
		try{
			const fresh=await readValue(e,'read',frame(view,selected.index),8,1032,b=>row(b,selected.index));
			if(fields.some(key=>fresh[key]!==selected[key])){throw Error('Selection changed');}
			target=await readValue(e,'delete-prepare',frame(view,selected.index,true),8,8,b=>number(b).getBigUint64(0,true));
			if(!target){throw Error('Invalid target');}
			const attempt=await readValue(e,'delete-auth-begin',frame(target),4,4,b=>number(b).getUint32(0,true));
			current(e);
			if(!attempt||await reauthenticate(attempt,target)!==true){throw Error('Reauthentication required');}
			current(e);
			if(await approvePhysical(target)!==true){throw Error('Physical approval required');}
			current(e);
			// 承認コールバックはUIの進行確認に過ぎず、実際の承認は本体が強制する。
			dispatched=true;
			await send(e,'delete-commit',frame(target),0);
			// 削除成功後の一覧取得失敗は削除自体の失敗とは区別する。
			try{return {status:'deleted',catalog:await load(e)};}
			catch(_){return {status:'deleted',catalog:null};}
		}catch(_){
			if(dispatched){return {status:'unknown',catalog:null};}
			if(target&&e===epoch){try{await send(e,'delete-cancel',frame(target),0);}catch(_){}}
			return {status:'denied',catalog:null};
		}finally{busy=false;}
	}
	return {refresh,remove,invalidate,authenticate};
}
// Secure認証済み画面専用。ログアウト・切断・画面終了時は上位層からclearを呼ぶ。
function mountPasskeyManager(root,client,onBusy=()=>{}){
	const doc=root.ownerDocument;
	const el=(tag,value='')=>{const node=doc.createElement(tag);node.textContent=value;return node;};
	const button=(value)=>{const b=el('button',value);b.type='button';return b;};
	const section=el('section'),refresh=button('一覧を取得'),status=el('p','未取得'),search=el('input'),filter=el('select'),table=el('table'),details=el('div');
	search.type='search';search.setAttribute('aria-label','パスキー検索');filter.setAttribute('aria-label','RP IDで絞り込み');status.setAttribute('role','status');
	let catalog=null,selected=null,active=true,busy=false;
	const pin=el('input'),authenticate=button('CTAP PINで認証');
	const hasCm=typeof client.authenticate==='function';let cmReady=!hasCm,cmTimer=null,cmGeneration=0;
	function stopCmTimer(){if(cmTimer!==null){clearTimeout(cmTimer);cmTimer=null;}}
	function expireCm(){stopCmTimer();++cmGeneration;cmReady=false;pin.value='';client.invalidate();reset();controls();status.textContent='CTAP認証の期限切れ。削除中だった場合は結果不明です。再認証して一覧を取得してください。';}
	pin.type='password';pin.autocomplete='off';pin.setAttribute('aria-label','CTAP PIN');pin.maxLength=63;
	function controls(){refresh.disabled=busy||!cmReady;pin.disabled=authenticate.disabled=busy;onBusy(busy);}
	authenticate.onclick=async()=>{
		if(!active||busy||!hasCm){return;}
		busy=true;cmReady=false;stopCmTimer();++cmGeneration;reset();controls();status.textContent='CTAP認証中';
		try{
			const pending=client.authenticate(pin.value);pin.value='';
			const ok=await pending;if(!active){return;}
			cmReady=ok===true;if(cmReady){cmTimer=setTimeout(expireCm,115000);}status.textContent=cmReady?'CTAP認証済み。一覧を取得できます。':'CTAP認証に失敗しました。PINと試行制限を確認してください。';
		}catch(_){if(active){status.textContent='CTAP認証に失敗しました。';}}
		finally{pin.value='';busy=false;if(active){controls();}}
	};
	function reset(){
		catalog=null;selected=null;search.value='';filter.replaceChildren();table.replaceChildren();details.replaceChildren();search.disabled=filter.disabled=true;
	}
	function draw(){
		if(!active||!catalog){return;}
		selected=null;details.replaceChildren();table.replaceChildren();
		const head=table.createTHead().insertRow();
		for(const label of ['RP ID','サービス','アカウント','表示名','操作']){head.append(el('th',label));}
		const body=table.createTBody(),query=search.value.toLowerCase();
		for(const row of catalog.rows){
			if(filter.value&&row.rp!==filter.value){continue;}
			if(![row.rp,row.service,row.account,row.name].some(x=>x.toLowerCase().includes(query))){continue;}
			const tr=body.insertRow();
			for(const value of [row.rp,row.service,row.account,row.name]){const cell=el('td');const text=el('bdi',value||'—');cell.append(text);tr.append(cell);}
			const choose=button('削除対象に選択');choose.disabled=busy;
			tr.insertCell().append(choose);
			choose.onclick=()=>{if(active&&!busy&&root.contains(choose)){select(row);}};
		}
	}
	function setCatalog(value){
		reset();catalog=value;
		if(!catalog){return;}
		const all=el('option','すべてのRP ID');all.value='';filter.append(all);
		for(const rp of [...new Set(catalog.rows.map(row=>row.rp))].sort()){const option=el('option',rp);option.value=rp;filter.append(option);}
		search.disabled=filter.disabled=false;draw();
	}
	function select(row){
		selected=row;details.replaceChildren();
		details.append(el('p','削除対象'));
		for(const [label,value] of [['RP ID',row.rp],['サービス',row.service],['アカウント',row.account],['表示名',row.name]]){const line=el('p',label+': ');line.append(el('bdi',value||'—'));details.append(line);}
		details.append(el('p','削除は復元できません。登録先サービス側の登録情報は削除されません。代替のログイン・復旧手段を確認してください。所有者の再認証と本体の新規物理承認が必要です。'));
		const label=el('label'),check=el('input'),go=button('この1件を削除'),cancel=button('取消');check.type='checkbox';go.disabled=true;
		label.append(check,doc.createTextNode(' 上記の1件を削除することを確認しました'));
		details.append(label,go,cancel);
		check.onchange=()=>{go.disabled=!check.checked;};
		cancel.onclick=()=>{if(active&&!busy){selected=null;details.replaceChildren();}};
		go.onclick=async()=>{
			if(!active||busy||selected!==row||!check.checked||!root.contains(go)){return;}
			busy=true;const cm=cmGeneration;controls();reset();status.textContent='再認証・物理承認後に削除します。';
			try{
				const result=await client.remove(row,true);
				if(!active||cm!==cmGeneration){return;}
				setCatalog(result.catalog);if(!result.catalog&&hasCm){cmReady=false;stopCmTimer();}
				if(result.status==='deleted'){status.textContent=result.catalog?'削除完了。 '+summary(result.catalog):'削除完了。必要に応じてCTAP再認証し、一覧を手動で再取得してください。';}
				else if(result.status==='unknown'){status.textContent='削除結果不明。再送せずCTAP再認証し、一覧を手動で再取得してください。';}
				else{status.textContent='削除は確認できませんでした。一覧を再取得してください。';}
			}catch(_){if(active&&cm===cmGeneration){status.textContent='結果不明。再送せず一覧を手動で再取得してください。';}}
			finally{busy=false;if(active){controls();draw();}}
		};
	}
	function summary(value){return '登録済み '+value.existing+' 件 / 空き '+value.remaining+' 件';}
	refresh.onclick=async()=>{
		if(!active||busy||!cmReady){return;}
		busy=true;const cm=cmGeneration;controls();reset();status.textContent='取得中';
		try{
			const value=await client.refresh();
			if(!active||cm!==cmGeneration){return;}
			setCatalog(value);if(!value&&hasCm){cmReady=false;stopCmTimer();}status.textContent=value?summary(value):'取得できませんでした。再認証または再接続してください。';
		}catch(_){if(active&&cm===cmGeneration){if(hasCm){cmReady=false;stopCmTimer();}status.textContent='取得できませんでした。';}}
		finally{busy=false;if(active){controls();draw();}}
	};
	search.oninput=filter.onchange=()=>{if(active&&!busy){draw();}};
	section.append(el('h2','パスキー管理'),el('p','このKeyCore本体のdiscoverable credentialだけが対象です。他の認証器、クラウド、非discoverable credentialは一覧化されません。'));if(hasCm){section.append(el('p','Managerの所有者認証とは別にCTAP PIN認証が必要です。'),pin,authenticate);}section.append(refresh,status,search,filter,table,details);root.replaceChildren(section);reset();controls();
	return {clear(){active=false;stopCmTimer();++cmGeneration;pin.value='';client.invalidate();reset();root.replaceChildren();}};
}
// 所有者画面から明示的に選択する。閉じるまで他の所有者操作と同時実行しない。
function mountPasskeyPanel(root,csrf,onClose){
	const doc=root.ownerDocument,el=(tag,text='')=>{const x=doc.createElement(tag);x.textContent=text;return x;};
	const close=el('button','所有者画面に戻る'),prompt=el('section'),content=el('div');close.type='button';
	const request=createPasskeyHttpRequest(csrf,true);let active=true,answer=null,timer=null;
	function stopPrompt(){if(answer)answer(false);}
	function ask(secret){
		if(!active||answer)return Promise.resolve(false);
		return new Promise(resolve=>{
			const input=el('input'),ok=el('button',secret?'再認証する':'本体の物理承認を行った');const cancel=el('button','取消');ok.type=cancel.type='button';input.type='password';input.autocomplete='off';input.maxLength=128;
			prompt.replaceChildren(el('p',secret?'削除対象に対する所有者パスフレーズを再入力してください。':'本体で新しい物理承認を行ってから確定してください。'),...(secret?[input]:[]),ok,cancel);
			answer=value=>{if(!answer)return;answer=null;clearTimeout(timer);timer=null;const bytes=secret&&value?new TextEncoder().encode(input.value):value;input.value='';prompt.replaceChildren();resolve(bytes);};
			ok.onclick=()=>{if(active&&answer)answer(true);};cancel.onclick=stopPrompt;timer=setTimeout(stopPrompt,30000);
		});
	}
	async function reauth(attempt){
		const secret=await ask(true);if(!(secret instanceof Uint8Array))return false;
		try{if(!active||secret.length<8||secret.length>128)return false;const body=new Uint8Array(4+secret.length);new DataView(body.buffer).setUint32(0,attempt,true);body.set(secret,4);secret.fill(0);
			try{const response=await request('/api/v1/owner-authenticate',body);return active&&response.length===0;}finally{body.fill(0);}
		}finally{secret.fill(0);}
	}
	const client=createPasskeyManager(request,reauth,()=>ask(false)),manager=mountPasskeyManager(content,client,busy=>{close.disabled=busy;});
	root.replaceChildren(close,prompt,content);close.onclick=()=>{if(active&&!close.disabled)onClose();};
	return {clear(){active=false;stopPrompt();manager.clear();root.replaceChildren();}};
}
if(typeof module!=='undefined'&&module.exports){module.exports={createPasskeyHttpRequest,createPasskeyManager,mountPasskeyManager,mountPasskeyPanel};}
// 暗号学的検証を終えた平文だけを受け取る。通信・永続化・暗号処理は行わない。
const RecoveryBackup=(()=>{
	const MAX_BYTES=2*1024*1024, MAX_HISTORY=256*1024, MAX_INVENTORY=1024*1024, MAX_IMAGE=16+4*8192;
	const KINDS=['keyboard','revision','inventory'];
	const PASSKEYS=['fido2-discoverable','fido2-nondiscoverable','u2f'];
	const TYPES=[...PASSKEYS,'fido-pin','manager-pin','totp','hotp'];
	const SOURCES=['device','user','backup','host'];
	const TIMES=['created_at','registered_at','first_seen_at','last_verified_at','replaced_at','deleted_at','last_used_at'];
	const STATES=['pending','registered','old-registration-removed','deferred','not-required'];
	const accepted=new WeakSet(),offlineAccepted=new WeakSet();
	const fail=()=>{throw Error('バックアップの形式・内容が不正です。');};
	const bytes=value=>new TextEncoder().encode(JSON.stringify(value));
	const object=value=>value!==null&&typeof value==='object'&&!Array.isArray(value);
	const integer=(value,min,max)=>Number.isInteger(value)&&value>=min&&value<=max;
	const fields=(value,names)=>{if(!object(value)||Object.keys(value).length!==names.length||!names.every(k=>Object.hasOwn(value,k))){fail();}};
	// JSON.parseだけでは重複キーが上書きされるため、キーの復号後に重複を検査する。
	function strictJson(text){
		let p=0, count=0; const num=/-?(?:0|[1-9][0-9]*)/y;
		const whitespace=()=>{while(p<text.length&&' \t\r\n'.includes(text[p])){++p;}};
		const string=()=>{
			const start=p++;
			while(p<text.length){const c=text[p++];if(c==='\\'){++p;}else if(c==='"'){try{return JSON.parse(text.slice(start,p));}catch(_){fail();}}}
			fail();
		};
		function value(depth){
			if(depth>32||++count>100000){fail();}whitespace();const c=text[p];
			if(c==='"'){return string();}
			if(c==='{'||c==='['){
				++p;const obj=c==='{', end=obj?'}':']', result=obj?Object.create(null):[];
				whitespace();if(text[p]===end){++p;return result;}
				while(true){
					if(obj){whitespace();if(text[p]!=='"'){fail();}const key=string();whitespace();if(Object.hasOwn(result,key)||text[p++]!==':'){fail();}result[key]=value(depth+1);}
					else{result.push(value(depth+1));}
					whitespace();const separator=text[p++];if(separator===end){return result;}if(separator!==','){fail();}
				}
			}
			for(const [word,result] of [['true',true],['false',false],['null',null]]){if(text.startsWith(word,p)){p+=word.length;return result;}}
			num.lastIndex=p;const match=num.exec(text);
			// 現行形式の数値フィールドは整数のみ。丸めによるID衝突を拒否する。
			if(!match||match[0].length>17){fail();}const n=Number(match[0]);
			if(!integer(n,-(2**53),2**53)||BigInt(match[0])!==BigInt(n)){fail();}p=num.lastIndex;return n;
		}
		const result=value(0);whitespace();if(p!==text.length){fail();}return result;
	}
	function label(value,limit,required=false){
		if(typeof value!=='string'||(required&&/^[\u0009-\u000d\u001c-\u0020\u0085\u00a0\u1680\u2000-\u200a\u2028\u2029\u202f\u205f\u3000]*$/u.test(value))){fail();}
		let count=0;for(const c of value){const n=c.codePointAt(0);if(++count>limit||n<32||(n>=0xd800&&n<=0xdfff)){fail();}}
	}
	function validDate(value,second,history=false){
		if(typeof value!=='string'||!(second?/^[0-9]{4}-[0-9]{2}-[0-9]{2}T[0-9]{2}:[0-9]{2}:[0-9]{2}Z$/:/^[0-9]{4}-[0-9]{2}-[0-9]{2}$/).test(value)){fail();}
		// $は末尾改行の前にも一致するため、長さも固定する。
		if(value.length!==(second?20:10)){fail();}
		const y=Number(value.slice(0,4)),m=Number(value.slice(5,7)),d=Number(value.slice(8,10));
		const days=[31,y%4===0&&(y%100!==0||y%400===0)?29:28,31,30,31,30,31,31,30,31,30,31];
		if(y<(history?1000:1)||m<1||m>12||d<1||d>days[m-1]||(second&&(Number(value.slice(11,13))>23||Number(value.slice(14,16))>59||Number(value.slice(17,19))>59))){fail();}
	}
	function validateTime(t){
		if(t===null){return;}fields(t,['value','precision','source','confidence']);
		if(!SOURCES.includes(t.source)||!['verified','reported','estimated'].includes(t.confidence)||!['day','second'].includes(t.precision)){fail();}validDate(t.value,t.precision==='second');
	}
	function inventory(doc,allowV4=false){
		if(doc?.version===4&&!allowV4){fail();}
		fields(doc,doc?.version===4?['version','items','replacements','device_ids']:doc?.version===3?['version','items','replacements']:['version','items']);
		if(![1,2,3,4].includes(doc.version)||!Array.isArray(doc.items)||doc.items.length>1024||bytes(doc).length>MAX_INVENTORY){fail();}
		const names=['id','kind','device','service','rp_id','account','comment','source','presence','pin_configured','recovery','times'];
		if(doc.version>=2){names.push('display_label');}const items=new Map();
		for(const i of doc.items){
			fields(i,names);
			if(typeof i.id!=='string'||i.id.length!==32||!/^[0-9a-f]{32}$/.test(i.id)||items.has(i.id)||!TYPES.includes(i.kind)||!SOURCES.includes(i.source)||!['present','removed','unknown'].includes(i.presence)||!STATES.includes(i.recovery)){fail();}
			items.set(i.id,i);
			for(const [k,limit] of [['device',128],['service',256],['rp_id',253],['account',256],['comment',512]]){label(i[k],limit,k==='device');}
			if(doc.version>=2){label(i.display_label,128);if(!PASSKEYS.includes(i.kind)&&i.display_label){fail();}}
			if(['fido-pin','manager-pin'].includes(i.kind)){if(i.rp_id||i.account||(i.pin_configured!==null&&typeof i.pin_configured!=='boolean')){fail();}}else if(i.pin_configured!==null){fail();}
			fields(i.times,TIMES);for(const t of Object.values(i.times)){validateTime(t);}
		}
		if(doc.version===4){
			const mapping=doc.device_ids;if(!object(mapping)||Object.keys(mapping).length>items.size){fail();}
			for(const [key,id] of Object.entries(mapping)){if(!items.has(key)||typeof id!=='string'||id.length!==36||!/^kc1-[0-9a-f]{32}$/.test(id)||id==='kc1-'+'0'.repeat(32)){fail();}}
		}
		if(doc.version<3){return;}
		const links=doc.replacements;if(!object(links)||Object.keys(links).length>items.size){fail();}const seen=new Set();
		for(const [old,next] of Object.entries(links)){
			if(typeof next!=='string'||old===next||!items.has(old)||!items.has(next)||seen.has(next)){fail();}seen.add(next);
			const a=items.get(old),b=items.get(next);if(!PASSKEYS.includes(a.kind)||!PASSKEYS.includes(b.kind)||a.rp_id!==b.rp_id||a.account!==b.account){fail();}label(a.rp_id,253,true);label(a.account,256,true);
		}
		for(let old of Object.keys(links)){const visited=new Set();while(Object.hasOwn(links,old)){if(visited.has(old)){fail();}visited.add(old);old=links[old];}}
	}
	function image(value){
		if(typeof value!=='string'||value.length>4*Math.ceil(MAX_IMAGE/3)||!value.length||!/^(?:[A-Za-z0-9+/]{4})*(?:[A-Za-z0-9+/]{2}==|[A-Za-z0-9+/]{3}=)?$/.test(value)||value.length%4){fail();}
		let raw;try{raw=atob(value);}catch(_){fail();}if(btoa(raw)!==value||raw.length<20||raw.length>MAX_IMAGE){fail();}
		const data=Uint8Array.from(raw,c=>c.charCodeAt(0));let map;try{map=decode(data);}catch(_){fail();}
		if(!map.board||map.keys*map.layers>8192){fail();}return map;
	}
	function history(doc,single){
		fields(doc,['version','active','next_id','items']);
		if(doc.version!==1||!Array.isArray(doc.items)||doc.items.length<1||doc.items.length>5||(single&&doc.items.length!==1)||bytes(doc).length>MAX_HISTORY){fail();}
		let last=0, geometry=null;const ids=new Set(), images=new Set();
		for(const i of doc.items){
			fields(i,['id','name','comment','saved_at','protected','image']);
			if(!integer(i.id,1,Number.MAX_SAFE_INTEGER)||i.id<=last||typeof i.protected!=='boolean'||images.has(i.image)){fail();}
			last=i.id;ids.add(i.id);images.add(i.image);label(i.name,80,true);label(i.comment,512);validDate(i.saved_at,true,true);
			const m=image(i.image),g=[m.board,m.keys,m.layers].join(':');if(geometry!==null&&g!==geometry){fail();}geometry=g;
		}
		if(!ids.has(doc.active)||!integer(doc.next_id,last+1,2**53)){fail();}
	}
	// 本体のSS44 KCH/KCE v1/v2は旧PC履歴とは別の版2セクションで収録する。
	function deviceHistory(doc,single){
		fields(doc,['version','image']);
		const board=0x53533434,imageBytes=1952,entryBytes=64+imageBytes,maxEntries=10,sizes=single?[2032,3152]:[20192];
		if(doc.version!==2||typeof doc.image!=='string'||!sizes.some(size=>doc.image.length===4*Math.ceil(size/3))){fail();}
		let raw;try{raw=atob(doc.image);}catch(_){fail();}
		if(!sizes.includes(raw.length)||btoa(raw)!==doc.image){fail();}
		const data=Uint8Array.from(raw,c=>c.charCodeAt(0));
		const view=new DataView(data.buffer),u32=p=>view.getUint32(p,true),u16=p=>view.getUint16(p,true),zero=(p,n)=>!data.subarray(p,p+n).some(x=>x);
		const magic=(p,s)=>Array.from(s,(c,i)=>data[p+i]===c.charCodeAt(0)).every(Boolean);
		const checkParts=(k,n,x)=>{
			const d=k+896;
			if(n<16||n>1040||(n-16)%32||x>1112){fail();}
			const map=decode(data.subarray(k,d));
			if(map.board!==board||map.keys!==44||map.layers!==5||!magic(d,'KCTD')||data[d+4]!==1||data[d+5]!==5||u16(d+6)!==44||u32(d+8)!==board||u32(d+n-4)!==crc32(data.subarray(d,d+n-4))){fail();}
			let previous=-1;
			for(let q=d+12;q<d+n-4;q+=32){
				const key=u16(q),layer=data[q+2],count=data[q+4],mask=data[q+5],index=44*layer+key;
				if(key>=44||layer>=5||data[q+3]||count<1||count>3||mask>=(1<<(count-1))||index<=previous){fail();}
				previous=index;
				for(let i=0;i<6;i++){
					const at=q+8+4*i,used=i<count||i===3||(i>=4&&(mask&(1<<(i-4))));
					if(used?(!validate(Array.from(data.subarray(at,at+4)),5)||data[at+3]!==0):!zero(at,4)){fail();}
				}
			}
			if(x){KeyCoreInputExtensions.decode(data.subarray(d+n,d+n+x),{board,keys:44,layers:5,reserved:(1n<<18n)|(1n<<20n)|(1n<<21n)});}
		};
		const checkImage=(p,version)=>{
			if(!magic(p,'KCHI')||data[p+4]!==version||!zero(p+5,3)||u32(p+8)!==896){fail();}
			const n=u32(p+12),x=version===2?u32(p+16):0,k=p+(version===2?24:16),end=k+896+n+x,limit=p+(version===2?3072:1952);
			if(end>limit||(version===2&&!zero(p+20,4))||!zero(end,limit-end)){fail();}
			checkParts(k,n,x);
		};
		const entry=(p,compact=false)=>{
			const id=u32(p),flags=data[p+4],length=data[p+5];
			if(!id||flags>=16||((flags&2)&&!(flags&1))||length>32||!zero(p+6,2)||!zero(p+8+length,(compact?32:56)-length)||(compact&&!zero(p+48,16))){fail();}
			let name;try{name=new TextDecoder('utf-8',{fatal:true,ignoreBOM:true}).decode(data.subarray(p+8,p+8+length));}catch(_){fail();}
			for(const c of name){const n=c.codePointAt(0);if(n<32||(n>=0x7f&&n<=0x9f)){fail();}}
			return {id,name,profile:!!(flags&1),active:!!(flags&2),protected:!!(flags&4),recovery_required:!!(flags&8)};
		};
		try{
			if(single){
				const version=data[3],size=version===2?3072:1952;
				if(!magic(0,'KCE')||![1,2].includes(version)||data.length!==80+size||u32(4)!==board||u32(8)!==size||u32(12)){fail();}
				checkImage(80,version);return {board,items:[entry(16)]};
			}
			const revision=u32(8),history=u32(12),profiles=u32(16),count=u32(20);
			const version=data[3],size=u32(24),items=[];
			if(!magic(0,'KCH')||![1,2].includes(version)||u32(4)!==board||!revision||!profiles||history+profiles>maxEntries||count<1||count>maxEntries||u32(28)){fail();}
			if(version===1){
				if(size!==imageBytes||!zero(32+count*entryBytes,(maxEntries-count)*entryBytes)){fail();}
				for(let i=0;i<count;i++){const p=32+i*entryBytes;items.push(entry(p));checkImage(p+64,1);}
			}else{
				if(size<32||size>data.length||!zero(size,data.length-size)){fail();}
				let p=32;
				for(let i=0;i<count;i++){
					if(p+960>size){fail();}const n=u32(p+40),x=u32(p+44),end=p+960+n+x;
					if(end>size){fail();}items.push(entry(p,true));checkParts(p+64,n,x);p=end;
				}
				if(p!==size){fail();}
			}
			const profileCount=items.filter(e=>e.profile).length;
			if(new Set(items.map(e=>e.id)).size!==count||items.filter(e=>e.active).length!==1||profileCount>profiles||count-profileCount>history){fail();}
			return {board,revision,history_limit:history,profile_limit:profiles,items};
		}finally{data.fill(0);}
	}
	function freeze(value){if(value!==null&&typeof value==='object'){for(const v of Object.values(value)){freeze(v);}Object.freeze(value);}return value;}
	// 本体Secure台帳の読み取りにも同じ厳格な形式検査を使用する。
	function decodeInventoryInternal(data,allowV4){
		if(!(data instanceof Uint8Array)||!data.length||data.length>MAX_INVENTORY){fail();}
		let text;try{text=new TextDecoder('utf-8',{fatal:true,ignoreBOM:true}).decode(data);}catch(_){fail();}
		const doc=strictJson(text);inventory(doc,allowV4);return freeze(doc);
	}
	function decodeInventory(data){return decodeInventoryInternal(data,false);}
	// 評価用の明示入口。通常のManager・バックアップ読取りから呼ばない。
	function decodeInventoryEvaluation(data){return decodeInventoryInternal(data,true);}
	// 復旧HTMLの参照・再暗号化だけにv4を許可し、通常経路に検証済み判定を流用しない。
	function decodeDocumentInternal(data,offline){
		if(!(data instanceof Uint8Array)||!data.length||data.length>MAX_BYTES){fail();}
		let text;try{text=new TextDecoder('utf-8',{fatal:true,ignoreBOM:true}).decode(data);}catch(_){fail();}
		const doc=strictJson(text);fields(doc,['version','sections']);const sections=doc.sections;
		if(doc.version!==1||!object(sections)||!Object.keys(sections).length||Object.keys(sections).some(k=>!KINDS.includes(k))||(Object.hasOwn(sections,'keyboard')&&Object.hasOwn(sections,'revision'))){fail();}
		for(const [kind,value] of Object.entries(sections)){if(kind==='inventory'){inventory(value,offline);}else if(value?.version===2){deviceHistory(value,kind==='revision');}else{history(value,kind==='revision');}}
		freeze(doc);(offline?offlineAccepted:accepted).add(doc);return doc;
	}
	function decodeDocument(data){return decodeDocumentInternal(data,false);}
	function decodeOffline(data){return decodeDocumentInternal(data,true);}
	// 全履歴の検証後に指定IDの64B管理情報とKCHIだけをKCEとして取り出す。
	function extractDeviceEntry(doc,id){
		if(!integer(id,1,0xffffffff)){fail();}
		const info=deviceHistory(doc,false),index=info.items.findIndex(item=>item.id===id);
		if(index<0){fail();}
		const data=Uint8Array.from(atob(doc.image),c=>c.charCodeAt(0)),out=new Uint8Array(data[3]===2?3152:2032);
		try{
			const v=new DataView(out.buffer),version=data[3];out.set([75,67,69,version]);v.setUint32(4,info.board,true);v.setUint32(8,out.length-80,true);
			if(version===1){const p=32+2016*index;out.set(data.subarray(p,p+2016),16);}
			else{
				const source=new DataView(data.buffer);let p=32;
				for(let i=0;i<index;i++){p+=960+source.getUint32(p+40,true)+source.getUint32(p+44,true);}
				const n=source.getUint32(p+40,true),x=source.getUint32(p+44,true);
				out.set(data.subarray(p,p+40),16);out.set([75,67,72,73,2],80);
				v.setUint32(88,896,true);v.setUint32(92,n,true);v.setUint32(96,x,true);out.set(data.subarray(p+64,p+960+n+x),104);
			}
			const result={version:2,image:btoa(String.fromCharCode(...out))};deviceHistory(result,true);return result;
		}finally{data.fill(0);out.fill(0);}
	}
	// 検証済み文書からのみ部分抽出する。出力は暗号化処理へ渡す内部バッファであり、平文ファイルとして公開しない。
	function selectInternal(doc,kinds,entryId,offline){
		if(!(offline?offlineAccepted:accepted).has(doc)||!Array.isArray(kinds)||!kinds.length||new Set(kinds).size!==kinds.length||kinds.some(k=>typeof k!=='string'||!Object.hasOwn(doc.sections,k))){fail();}
		if(entryId!==null&&(!kinds.includes('keyboard')||doc.sections.keyboard.version!==2)){fail();}
		const sections=Object.create(null);
		for(const k of kinds){if(k==='keyboard'&&entryId!==null){sections.revision=extractDeviceEntry(doc.sections[k],entryId);}else{sections[k]=doc.sections[k];}}
		const result=bytes({version:1,sections});
		try{decodeDocumentInternal(result,offline);return result;}
		catch(error){result.fill(0);throw error;}
	}
	function select(doc,kinds,entryId=null){return selectInternal(doc,kinds,entryId,false);}
	function selectOffline(doc,kinds,entryId=null){return selectInternal(doc,kinds,entryId,true);}
	const offline=Object.freeze({decode:decodeOffline,select:selectOffline});
	return Object.freeze({MAX_BYTES,decode:decodeDocument,decodeInventory,decodeInventoryEvaluation,select,keymap:image,deviceHistory,offline});
})();
// 検証・復号済みの台帳を受け取り、表示と編集要求の通知を行う。通信・保存・復号は行わない。
function renderRecoveryInventory(root, inventory, onRecoveryChange=null, onMetadataChange=null){
	root.replaceChildren();
	if(inventory===null){ return; }
	// 個体対応表付き台帳は、復旧HTML内の読取り専用表示に限定する。
	if(inventory.version===4&&(onRecoveryChange||onMetadataChange||!inventory.device_ids)){throw new Error('read-only recovery inventory');}
	if(![1,2,3,4].includes(inventory.version)||!Array.isArray(inventory.items)||inventory.items.length>1024){ throw new Error('invalid recovery inventory'); }
	const states={pending:'未対応',registered:'再登録済み（申告）','old-registration-removed':'旧登録削除確認（申告）',deferred:'保留','not-required':'対象外'};
	const presence={present:'取得時に存在',removed:'削除の記録あり',unknown:'不明'};
	const sources={device:'認証器',user:'利用者',backup:'バックアップ',host:'ホスト'};
	const confidence={verified:'確認済み',reported:'申告',estimated:'推定'};
	const times={created_at:'作成日時',registered_at:'登録日時',first_seen_at:'初回確認',last_verified_at:'最終確認',replaced_at:'置換日時',deleted_at:'削除日時',last_used_at:'最終使用'};
	const doc=root.ownerDocument;
	const element=(tag,value)=>{const e=doc.createElement(tag);e.textContent=value;return e;};
	const section=doc.createDocumentFragment();
	section.append(element('p','この台帳だけでは登録先の全件列挙やアカウント復旧を保証できません。存在状態は過去の記録であり、サービス側の現在の登録状態を示しません。代替認証器やサービスの復旧手段を利用してください。'));
	const table=doc.createElement('table');
	const head=table.createTHead().insertRow();
	for(const label of ['サービス・RP ID','アカウント','認証方式・機器','取得元・存在状態','日時・メモ','再登録の進捗','新旧関連付け']){head.append(element('th',label));}
	const body=table.createTBody();
	const controls=doc.createElement('div');
	const sort=doc.createElement('select');sort.setAttribute('aria-label','日時の並べ替え');
	for(const [key,label] of Object.entries(times)){
		const option=element('option',label);option.value=key;sort.append(option);
	}
	sort.value='registered_at';
	const direction=doc.createElement('select');direction.setAttribute('aria-label','並べ替え順');
	for(const [value,label] of [['desc','新しい順'],['asc','古い順']]){
		const option=element('option',label);option.value=value;direction.append(option);
	}
	controls.append(element('span','並べ替え: '),sort,direction);section.append(controls);
	const format=new Intl.DateTimeFormat('ja-JP',{year:'numeric',month:'2-digit',day:'2-digit',hour:'2-digit',minute:'2-digit',second:'2-digit',hourCycle:'h23',timeZoneName:'short'});
	const items=new Map(inventory.items.map(i=>[i.id,i]));
	const links=inventory.version>=3?inventory.replacements:{};
	const incoming=new Map(Object.entries(links).map(([a,b])=>[b,a]));
	function renderRows(){
		body.replaceChildren();
		const field=sort.value, sign=direction.value==='asc'?1:-1;
		const ordered=inventory.items.slice().sort((a,b)=>{
			const x=a.times[field],y=b.times[field];
			if(x===null||y===null){return Number(x===null)-Number(y===null);}
			const xd=x.value.slice(0,10),yd=y.value.slice(0,10);
			if(xd!==yd){return sign*(xd<yd?-1:1);}
			if(x.precision!==y.precision){return x.precision==='day'?1:-1;}
			return x.value===y.value?0:sign*(x.value<y.value?-1:1);
		});
		for(const item of ordered){
			const row=body.insertRow();
			const append=value=>row.append(element('td',value||'不明'));
			append([item.service,item.rp_id].filter(Boolean).join(' / '));
			append(item.account);
			const id=inventory.version===4?' / 個体ID: '+(inventory.device_ids[item.id]||'不明'):'';
			append(item.kind+' / '+item.device+id);
			append(`${sources[item.source]} / ${presence[item.presence]}`);
			const detail=row.insertCell();
			const disclosure=doc.createElement('details');
			disclosure.append(element('summary',item.display_label||'詳細'));
			for(const [key,label] of Object.entries(times)){
				const t=item.times[key];
				disclosure.append(element('div',`${label}: ${t===null?'不明':`${t.precision==='day'?t.value:`${format.format(new Date(t.value))} [${t.value}]`}（${t.precision==='day'?'日付のみ':'UTC秒精度'} / ${sources[t.source]} / ${confidence[t.confidence]}）`}`));
			}
			if(item.kind==='fido-pin'||item.kind==='manager-pin'){disclosure.append(element('div',item.pin_configured===null?'PIN設定状態不明':item.pin_configured?'PIN設定あり':'PIN設定なし'));}
			if(item.comment){disclosure.append(element('div',`メモ: ${item.comment}`));}
			if(typeof onMetadataChange==='function'&&['fido2-discoverable','fido2-nondiscoverable','u2f'].includes(item.kind)){
				disclosure.append(element('div',`台帳ID: ${item.id}`));
				disclosure.append(element('p','同じ名前でも別の登録があります。メモ・表示ラベルだけを変更します。PIN、秘密鍵、復旧コードは入力しないでください。'));
				const label=doc.createElement('input'), comment=doc.createElement('input');
				label.type=comment.type='text';
				label.setAttribute('aria-label','表示ラベル');comment.setAttribute('aria-label','メモ');
				label.autocomplete=comment.autocomplete='off';label.spellcheck=comment.spellcheck=false;
				label.value=item.display_label||'';comment.value=item.comment||'';
				const button=element('button','付加情報を更新');button.type='button';
				const status=element('div','');status.setAttribute('role','status');
				const expected=structuredClone(item);
				// Python側と同じUnicodeコードポイント数で検査する。保存先でも再検証する。
				const valid=(value,max)=>Array.from(value).length<=max&&!Array.from(value).some(c=>{const n=c.codePointAt(0);return n<32||(n>=0xd800&&n<=0xdfff);});
				button.onclick=()=>{
					if(!root.contains(button)){return;}
					if(!valid(comment.value,512)||!valid(label.value,128)){status.textContent='ラベル128文字、メモ512文字以内で、制御文字を含めないでください。';return;}
					status.textContent='';
					// 画面上の台帳を先に書き換えず、両項目の更新を上位層へ委ねる。
					onMetadataChange(structuredClone(expected),comment.value,label.value);
				};
				disclosure.append(element('div','秘密鍵・PIN・復旧コード等を入力しないでください。'),element('div','表示ラベル（128文字以内）'),label,element('div','メモ（512文字以内）'),comment,button,status);
			}
			detail.append(disclosure);
			const progress=row.insertCell();
			progress.append(element('div',states[item.recovery]));
			if(typeof onRecoveryChange==='function'){
				const select=doc.createElement('select');
				select.setAttribute('aria-label','再登録の進捗');
				for(const [value,label] of Object.entries(states)){
					const option=element('option',label);option.value=value;select.append(option);
				}
				select.value=item.recovery;
				const button=element('button','進捗変更');button.type='button';
				// 表示済みの選択と申告だけを渡す。成功・再描画・認証は上位層が担当する。
				const expected=structuredClone(item);
				button.onclick=()=>{if(root.contains(button)){onRecoveryChange(structuredClone(expected),select.value);}};
				progress.append(select,button);
			}
			const related=row.insertCell();
			const describe=id=>{const i=items.get(id);return `${i.device} / ${i.display_label||i.account||i.id}`;};
			if(incoming.has(item.id)){related.append(element('div',`旧: ${describe(incoming.get(item.id))}`));}
			if(Object.hasOwn(links,item.id)){related.append(element('div',`新: ${describe(links[item.id])}`));}
			if(!related.childNodes.length){related.textContent='なし';}
		}
	}
	sort.onchange=direction.onchange=()=>{if(root.contains(sort)){renderRows();}};
	renderRows();section.append(table);root.append(section);
}
// Secure認証済みの要求関数を受け取る。通信の自動再送・外部送信・永続キャッシュは行わない。
function createInventoryManager(request,decodeInventory){
	if(typeof request!=='function'||typeof decodeInventory!=='function'){throw Error('Invalid inventory manager configuration');}
	const prefix='/api/v1/inventory-',encoder=new TextEncoder();
	let epoch=0,busy=false,snapshot=null;
	function current(e){if(e!==epoch){throw Error('Stale session');}}
	function valid(value,max){return typeof value==='string'&&Array.from(value).length<=max&&!Array.from(value).some(c=>{const n=c.codePointAt(0);return n<32||(n>=0xd800&&n<=0xdfff);});}
	async function load(e){
		current(e);const raw=await request(prefix+'read',new Uint8Array(0));
		try{
			current(e);if(!(raw instanceof Uint8Array)||raw.length<5||raw.length>4100){throw Error('Invalid inventory response');}
			const generation=new DataView(raw.buffer,raw.byteOffset,raw.byteLength).getUint32(0,true);
			if(!generation){throw Error('Invalid inventory generation');}
			const inventory=decodeInventory(raw.subarray(4));
			current(e);snapshot=Object.freeze({generation,inventory});return snapshot;
		}finally{if(raw instanceof Uint8Array){raw.fill(0);}}
	}
	async function refresh(){
		if(busy){return null;}busy=true;snapshot=null;const e=epoch;
		try{return await load(e);}catch(_){return null;}finally{busy=false;}
	}
	function invalidate(){++epoch;snapshot=null;if(typeof request.abort==='function')request.abort();}
	async function edit(view,expected,comment,label){
		if(busy||!snapshot||view!==snapshot||!expected||typeof expected.id!=='string'||!/^[0-9a-f]{32}$/.test(expected.id)||expected.id.length!==32||!valid(comment,512)||!valid(label,128)){return {status:'denied',view:null};}
		const item=snapshot.inventory.items.find(i=>i.id===expected.id);
		if(!item||!['fido2-discoverable','fido2-nondiscoverable','u2f'].includes(item.kind)||JSON.stringify(item)!==JSON.stringify(expected)){return {status:'denied',view:null};}
		busy=true;const e=epoch,generation=snapshot.generation;snapshot=null;
		const c=encoder.encode(comment),l=encoder.encode(label),body=new Uint8Array(40+c.length+l.length),wire=new DataView(body.buffer);
		wire.setUint32(0,generation,true);body.set(encoder.encode(item.id),4);wire.setUint16(36,c.length,true);wire.setUint16(38,l.length,true);body.set(c,40);body.set(l,40+c.length);c.fill(0);l.fill(0);
		try{
			current(e);const response=await request(prefix+'metadata-edit',body);
			try{current(e);if(!(response instanceof Uint8Array)||response.length!==0){throw Error('Invalid edit response');}}finally{if(response instanceof Uint8Array){response.fill(0);}}
			try{return {status:'saved',view:await load(e)};}catch(_){return {status:e===epoch?'saved':'unknown',view:null};}
		}catch(_){return {status:'unknown',view:null};}finally{body.fill(0);busy=false;}
	}
	return {refresh,edit,invalidate};
}
// 画面終了・切断・ログアウト時はclearを呼ぶ。編集後は本体から取得した記録だけを表示する。
function mountInventoryManager(root,client,render=renderRecoveryInventory,onBusy=()=>{}){
	const doc=root.ownerDocument,section=doc.createElement('section'),button=doc.createElement('button'),status=doc.createElement('p'),table=doc.createElement('div');
	button.type='button';button.textContent='認証情報台帳を取得';status.setAttribute('role','status');status.textContent='未取得';section.append(button,status,table);root.replaceChildren(section);
	let active=true,busy=false,view=null;
	function reset(){view=null;render(table,null);}
	function show(next){
		view=next;render(table,next?next.inventory:null,null,next?(expected,comment,label)=>update(next,expected,comment,label):null);
	}
	async function update(selected,expected,comment,label){
		if(!active||busy||selected!==view){return;}
		busy=true;button.disabled=true;onBusy(true);reset();status.textContent='保存中';
		try{
			const result=await client.edit(selected,expected,comment,label);if(!active){return;}
			show(result.view);
			status.textContent=result.status==='saved'?(result.view?'保存しました。':'保存しました。台帳を手動で再取得してください。'):'更新結果を確認できません。再送せず台帳を手動で再取得してください。';
		}catch(_){if(active){status.textContent='更新結果不明。再送せず台帳を手動で再取得してください。';}}
		finally{busy=false;if(active){button.disabled=false;onBusy(false);}}
	}
	button.onclick=async()=>{
		if(!active||busy){return;}busy=true;button.disabled=true;onBusy(true);reset();status.textContent='取得中';
		try{const next=await client.refresh();if(active){show(next);status.textContent=next?'取得しました。':'取得できませんでした。再接続または再取得してください。';}}
		catch(_){if(active){status.textContent='取得できませんでした。';}}finally{busy=false;if(active){button.disabled=false;onBusy(false);}}
	};
	function clear(){if(!active){return;}active=false;client.invalidate();reset();root.replaceChildren();doc.defaultView?.removeEventListener('pagehide',clear);}
	doc.defaultView?.addEventListener('pagehide',clear);
	return {clear};
}
// 本体の限定台帳経路へ接続する。再送せず、終了時に通信を中止する。
function createInventoryHttpRequest(csrf,actions=false){
	if(globalThis.location?.protocol!=='https:'||!globalThis.isSecureContext||typeof csrf!=='string'||!/^[0-9a-f]{32}$/.test(csrf)){throw Error('Secure Manager required');}
	const formats=actions===true?new Map([
		['/api/v1/inventory-import-prepare',[17,8]],['/api/v1/inventory-recheck-prepare',[37,8]],
		['/api/v1/inventory-action-auth-begin',[8,4]],['/api/v1/inventory-action-cancel',[8,0]],['/api/v1/inventory-action-commit',[8,0]],
	]):null;
	let pending=null;
	async function request(path,body){
		const format=formats?.get(path);
		const read=path==='/api/v1/inventory-read',edit=path==='/api/v1/inventory-metadata-edit';
		if(pending||!(body instanceof Uint8Array)||!(read&&body.length===0||edit&&body.length>=40&&body.length<=2600||format&&body.length===format[0])){throw Error('Invalid request');}
		const controller=new AbortController();pending=controller;const timer=setTimeout(()=>controller.abort(),120000);
		try{
			const r=await fetch(path,{method:'POST',headers:{'Content-Type':'application/octet-stream','X-KeyCore-CSRF':csrf},body,credentials:'same-origin',mode:'same-origin',cache:'no-store',redirect:'error',referrerPolicy:'same-origin',signal:controller.signal});
			const length=r.headers.get('Content-Length'),size=Number(length);
			if(controller.signal.aborted||r.status!==200||r.headers.get('Content-Type')!=='application/octet-stream'||!length||!/^(0|[1-9][0-9]{0,3})$/.test(length)||!(read&&size>=5&&size<=4100||edit&&size===0||format&&size===format[1])){throw Error('Invalid response');}
			const data=new Uint8Array(await r.arrayBuffer());if(controller.signal.aborted||data.length!==size){data.fill(0);throw Error('Invalid response');}return data;
		}finally{clearTimeout(timer);pending=null;body.fill(0);}
	}
	request.abort=()=>{if(pending)pending.abort();};return request;
}
// 台帳を閉じるまで所有者操作と他の機能画面を停止する。
function mountInventoryPanel(root,csrf,onClose,openActions=null){
	const doc=root.ownerDocument,close=doc.createElement('button'),content=doc.createElement('div');close.type='button';close.textContent='所有者画面に戻る';let active=true;
	const client=createInventoryManager(createInventoryHttpRequest(csrf),RecoveryBackup.decodeInventory);
	const actions=doc.createElement('button');actions.type='button';actions.textContent='本体のパスキーを台帳に取り込む・再照合する';
	const setBusy=busy=>{close.disabled=actions.disabled=busy;};
	let manager=mountInventoryManager(content,client,renderRecoveryInventory,setBusy);
	root.replaceChildren(close,content);close.onclick=()=>{if(active&&!close.disabled)onClose();};
	if(typeof openActions==='function'){
		root.insertBefore(actions,content);
		actions.onclick=()=>{
			if(!active||actions.disabled||!root.contains(actions)){return;}
			manager.clear();actions.remove();manager=openActions(content,csrf,setBusy);
		};
	}
	return {clear(){active=false;manager.clear();root.replaceChildren();}};
}
if(typeof module!=='undefined'&&module.exports){module.exports={createInventoryManager,mountInventoryManager,createInventoryHttpRequest,mountInventoryPanel};}
// Secureの全機能評価画面専用。CTAP PIN と所有者の再認証は別。通信結果を自動再送しない。
function mountInventoryActions(root,csrf,setBusy){
	const doc=root.ownerDocument,make=(tag,text='')=>{const node=doc.createElement(tag);node.textContent=text;return node;};
	const button=text=>{const b=make('button',text);b.type='button';return b;};
	const field=name=>{const x=make('input');x.type='password';x.autocomplete='off';x.setAttribute('aria-label',name);return x;};
	const section=make('section'),pin=field('台帳取得用CTAP PIN'),load=button('認証して本体と台帳を取得'),status=make('p'),rows=make('div'),form=make('div');
	const request=createInventoryHttpRequest(csrf,true),cm=createPasskeyHttpRequest(csrf,true);
	const inventory=createInventoryManager(request,RecoveryBackup.decodeInventory);
	const catalog=createPasskeyManager(cm,()=>false,()=>false);
	const encoder=new TextEncoder();
	let active=true,busy=false,epoch=0,timer=null,answer=null,committing=false;
	status.setAttribute('role','status');pin.maxLength=63;
	section.append(make('h2','本体のパスキーと台帳の照合'),make('p','この認証器の検出可能なパスキーだけが対象です。秘密鍵は取り込まず、登録先の認証情報も変更しません。'),pin,load,status,rows,form);
	root.replaceChildren(section);
	function current(e){if(!active||epoch!==e)throw Error('Expired');}
	function lock(value){busy=value;pin.disabled=load.disabled=value;setBusy(value);}
	function reset(){
		++epoch;clearTimeout(timer);pin.value='';rows.replaceChildren();
		if(answer)answer(false);
		form.replaceChildren();catalog.invalidate();inventory.invalidate();
	}
	function expire(){
		if(!active)return;
		reset();status.textContent=committing?'更新結果不明。再送せずに再取得してください。':'操作期限切れ。もう一度認証してください。';
	}
	function ask(password){
		return new Promise(resolve=>{
			const secret=field('台帳操作の所有者パスフレーズ'),ok=button(password?'所有者として再認証':'本体で承認したので確定'),cancel=button('操作を取り消す');
			if(password){secret.maxLength=128;form.append(secret);}
			else{form.append(make('p','本体でこの操作を物理承認してください。画面のボタンだけでは保存できません。'));}
			form.append(ok,cancel);
			const finish=value=>{if(answer!==finish)return;answer=null;secret.value='';form.replaceChildren();resolve(value);};
			answer=finish;
			cancel.onclick=()=>finish(false);
			ok.onclick=()=>{if(!password||secret.value)finish(password?encoder.encode(secret.value):true);};
			(password?secret:cancel).focus();
		});
	}
	// 取得時の一覧世代と行を再読し、表示した全欄の一致を確認する。本体でもCMの内部IDに拘束する。
	async function reselect(e,view,row){
		const body=new Uint8Array(12),v=new DataView(body.buffer);v.setBigUint64(0,view,true);v.setUint32(8,row.index,true);
		let reply;
		try{
			reply=await cm('/api/v1/passkeys-read',body);current(e);
			const data=new DataView(reply.buffer,reply.byteOffset,reply.byteLength),decoder=new TextDecoder('utf-8',{fatal:true,ignoreBOM:true});
			let at=0;
			for(const field of ['rp','service','account','name']){
				const n=data.getUint16(at,true);at+=2;
				if(n>256||at+n>reply.length||decoder.decode(reply.subarray(at,at+n))!==row[field])throw Error('Changed');
				at+=n;
			}
			if(at!==reply.length)throw Error('Invalid row');
		}finally{body.fill(0);if(reply)reply.fill(0);}
	}
	async function operate(e,inv,cmView,row,adding,title){
		let token,attempt,secret,auth,bytes,sent=false;
		lock(true);rows.replaceChildren(title);form.replaceChildren();status.textContent='操作対象の再確認中';
		try{
			if(adding)await reselect(e,cmView.view,row);
			current(e);
			bytes=new Uint8Array(adding?17:37);const v=new DataView(bytes.buffer);
			v.setUint32(0,inv.generation,true);
			if(adding){v.setBigUint64(4,cmView.view,true);v.setUint32(12,row.index,true);}
			else{bytes.set(encoder.encode(row.id),4);}
			bytes[bytes.length-1]=1;
			token=await request(adding?'/api/v1/inventory-import-prepare':'/api/v1/inventory-recheck-prepare',bytes);current(e);
			if(!token.some(Boolean))throw Error('No target');
			attempt=await request('/api/v1/inventory-action-auth-begin',token.slice());current(e);
			if(!attempt.some(Boolean))throw Error('No challenge');
			status.textContent='この1件について再認証してください。';
			secret=await ask(true);current(e);
			if(!secret||secret.length<8||secret.length>128)throw Error('Canceled');
			auth=new Uint8Array(4+secret.length);auth.set(attempt);auth.set(secret,4);secret.fill(0);
			const response=await cm('/api/v1/owner-authenticate',auth);
			if(response.length){response.fill(0);throw Error('Denied');}current(e);
			if(await ask(false)!==true)throw Error('Canceled');
			current(e);sent=committing=true;status.textContent='台帳に保存中';
			await request('/api/v1/inventory-action-commit',token.slice());current(e);
			status.textContent=adding?'台帳に1件取り込みました。再取得して確認してください。':'台帳の状態を1件更新しました。再取得して確認してください。';
		}catch(_){
			if(!sent&&active&&e===epoch&&token){try{await request('/api/v1/inventory-action-cancel',token.slice());}catch(_){}}
			if(active&&e===epoch)status.textContent=sent?'更新結果不明。再送せずに再取得してください。':'操作を中止しました。再取得してください。';
		}finally{
			for(const data of [token,attempt,secret,auth,bytes])if(data)data.fill(0);
			committing=false;if(active){reset();lock(false);}
		}
	}
	function display(e,inv,cmView){
		function line(row,adding,position){
			const p=make('p'),choose=button(adding?'取込対象に選択':'再照合対象に選択');
			const label=()=>[adding?row.rp:row.rp_id,row.service,row.account,adding?row.name:row.display_label].map(x=>make('bdi',x||'—'));
			const describe=node=>{node.append(make('bdi',String(position+1)+'. '));for(const part of label())node.append(part,doc.createTextNode(' / '));};
			describe(p);
			if(!adding)p.append(make('span',row.presence==='present'?'取得時に存在':'不明'));
			p.append(choose);rows.append(p);
			choose.onclick=()=>{
				if(!active||busy||epoch!==e||!rows.contains(choose))return;
				const title=make('p',adding?'取込対象：':'再照合対象：');describe(title);
				const label=make('label'),check=make('input'),go=button(adding?'台帳に取り込む':'本体と再照合する');
				check.type='checkbox';go.disabled=true;label.append(check,doc.createTextNode(' 上記の1件を確認しました'));
				check.onchange=()=>{go.disabled=!check.checked;};
				const warning=make('p',adding?'この公開情報を台帳に追加します。':'本体から見つからない場合は不明に変更します。サービス側の削除とは見なしません。');
				form.replaceChildren(title,warning,label,go);
				go.onclick=()=>{if(active&&!busy&&epoch===e&&check.checked&&form.contains(go))operate(e,inv,cmView,row,adding,title);};
			};
		}
		rows.append(make('h3','本体のパスキー'));
		for(const row of cmView.rows)line(row,true,row.index);
		rows.append(make('h3','台帳から再照合'));
		for(const [index,item] of inv.inventory.items.entries()){
			if(item.kind==='fido2-discoverable'&&item.source==='device'&&['present','unknown'].includes(item.presence))line(item,false,index);
		}
	}
	load.onclick=async()=>{
		if(!active||busy||!pin.value)return;
		let value=pin.value;reset();lock(true);const e=epoch;status.textContent='認証中';
		try{
			const auth=catalog.authenticate(value);value='';
			if(!await auth)throw Error('No grant');
			current(e);timer=setTimeout(expire,115000);
			const cmView=await catalog.refresh();current(e);
			const inv=await inventory.refresh();current(e);
			if(!inv||!cmView)throw Error('No view');
			display(e,inv,cmView);status.textContent='本体と台帳を取得しました。';
		}catch(_){if(active&&e===epoch){reset();status.textContent='取得できませんでした。保存庫の解除、CTAP PINと試行制限を確認してください。';}}
		finally{value='';if(active)lock(false);}
	};
	function clear(){active=false;reset();root.replaceChildren();doc.defaultView?.removeEventListener('pagehide',clear);}
	doc.defaultView?.addEventListener('pagehide',clear);
	return {clear};
}
const csrf=document.querySelector('meta[name=keycore-csrf]').content,inventoryRoot=document.getElementById('inventory');
const passkeyRoot=document.getElementById('passkeys');
const oathRoot=document.getElementById('oath');
let oathPanel=null;
function clearOath(){if(oathPanel){oathPanel.clear();oathPanel=null;}}
const editor=mountOwner(document.getElementById('editor'),csrf,{openInventory:close=>mountInventoryPanel(inventoryRoot,csrf,close,mountInventoryActions),openPasskeys:close=>mountPasskeyPanel(passkeyRoot,csrf,close),oathControls:true,beforeOperation:clearOath,vaultUnlocked:()=>{clearOath();oathPanel=mountOathManager(oathRoot,KeyCoreOathManager.createClient(KeyCoreOathManager.createHttpRequest(csrf)));}});
window.addEventListener('pagehide',()=>editor.clear());
document.addEventListener('visibilitychange',()=>{if(document.hidden)editor.clear();});
</script></body></html>)HTML";
static constexpr char hash[]="zKJEXZqCtAA85h+CBvz4C44Srm37FZPngn+TPiacJHM=";
}}
