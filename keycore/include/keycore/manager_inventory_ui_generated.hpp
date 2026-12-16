#pragma once
// scripts/sync_manager_owner_ui.py で生成する。直接編集しない。
namespace keycore { namespace manager_inventory_ui_detail {
static constexpr char after[]=R"HTML("><title>KeyCore Secure Manager</title></head><body><main><h1>KeyCore Secure Manager</h1><div id="editor"></div><div id="inventory"></div></main><script>'use strict';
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
const csrf=document.querySelector('meta[name=keycore-csrf]').content,inventoryRoot=document.getElementById('inventory');
const editor=mountOwner(document.getElementById('editor'),csrf,{openInventory:close=>mountInventoryPanel(inventoryRoot,csrf,close)});
window.addEventListener('pagehide',()=>editor.clear());
document.addEventListener('visibilitychange',()=>{if(document.hidden)editor.clear();});
</script></body></html>)HTML";
static constexpr char hash[]="89dGITZykAyGH/9WqTxyri7njKgJvn3gwV2ezplVxSc=";
}}
