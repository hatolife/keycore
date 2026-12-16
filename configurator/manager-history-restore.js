// 選択式復元HTTPのクライアント。ファイル復号と個体に拘束した暗号化転送は別の信頼済み処理が担当する。
function decodeHistoryRestorePreview(data,revision,destination,whole=false){
	if(typeof whole!=='boolean'||(whole&&destination!==0))throw Error('Ambiguous restore scope');
	if(!(data instanceof Uint8Array)||data.length<32||String.fromCharCode(...data.subarray(0,4))!=='KCRP'||data[4]!== (whole?2:1)||data[7]){throw Error('Invalid restore preview');}
	const v=new DataView(data.buffer,data.byteOffset,data.byteLength),beforeCount=data[5],afterCount=data[6],id=v.getBigUint64(8,true),beforeBytes=v.getUint32(20,true),afterBytes=v.getUint32(24,true),history=data[28],profiles=data[29],afterHistory=data[30],afterProfiles=data[31];
	if(!id||!revision||v.getUint32(16,true)!==revision||!beforeCount||beforeCount>10||!afterCount||afterCount>10||data.length!==32+40*(beforeCount+afterCount)||beforeBytes<32||afterBytes<32||!profiles||history+profiles>10||!afterProfiles||afterHistory+afterProfiles>10||(!whole&&(history!==afterHistory||profiles!==afterProfiles))){throw Error('Invalid restore geometry');}
	const decoder=new TextDecoder('utf-8',{fatal:true,ignoreBOM:true});let offset=32;
	function rows(count,history,profiles){
		const entries=[],ids=new Set();
		for(let i=0;i<count;++i){
			const key=v.getUint32(offset,true),flags=data[offset+4],n=data[offset+5],bytes=data.subarray(offset+8,offset+40);offset+=40;
			if(!key||ids.has(key)||flags>15||((flags&2)&&!(flags&1))||n>32||data[offset-34]||data[offset-33]||bytes.subarray(n).some(Boolean)){throw Error('Invalid restore entry');}
			const name=decoder.decode(bytes.subarray(0,n));if(/[\u0000-\u001f\u007f-\u009f]/u.test(name)){throw Error('Invalid restore name');}
			ids.add(key);entries.push(Object.freeze({id:key,flags,name}));
		}
		const p=entries.filter(x=>x.flags&1).length;if(p>profiles||count-p>history||entries.filter(x=>x.flags&2).length!==1){throw Error('Invalid restore counts');}
		return Object.freeze(entries);
	}
	const before=rows(beforeCount,history,profiles),after=rows(afterCount,afterHistory,afterProfiles),same=(a,b)=>a.id===b.id&&a.flags===b.flags&&a.name===b.name;
	if(whole){
		// 同じローカルIDは本体で全内容が一致した世代だけ。新規は本体が採番し、現用・保護・復帰必須は維持する。
		let last=Math.max(revision,...before.map(x=>x.id));
		for(const row of before){
			const found=after.find(x=>x.id===row.id);
			if(found?!same(row,found):(row.flags&14))throw Error('Invalid whole restore removal');
		}
		for(const row of after){
			if(!before.some(x=>x.id===row.id)&&((row.flags&10)||row.id!==++last))throw Error('Invalid whole restore insertion');
		}
		if(history===afterHistory&&profiles===afterProfiles&&before.length===after.length&&before.every((x,i)=>same(x,after[i])))throw Error('No change');
	}else if(destination){
		const i=before.findIndex(x=>x.id===destination);if(i<0||before[i].flags&14||after.length!==before.length||after[i].id!==destination||after[i].flags&10||(before[i].flags&1)!==(after[i].flags&1)||before.some((x,j)=>j!==i&&!same(x,after[j]))){throw Error('Unexpected restore overwrite');}
	}else{
		const last=Math.max(revision,...before.map(x=>x.id));if(after.length!==before.length+1||before.some((x,i)=>!same(x,after[i]))||after[before.length].id!==last+1||after[before.length].flags&10){throw Error('Unexpected restore insertion');}
	}
	return Object.freeze({id,revision,destination,beforeBytes,afterBytes,history,profiles,afterHistory,afterProfiles,whole,before,after});
}
// 同一オリジンの限定経路のみを受理する。暗号文と認証応答を保存しない。
function createHistoryRestoreHttpRequest(csrf){
	if(globalThis.location?.protocol!=='https:'||!globalThis.isSecureContext||typeof csrf!=='string'||!/^[0-9a-f]{32}$/.test(csrf)){throw Error('Secure Manager required');}
	let pending=null;
	async function request(op,body){
		const whole=op==='whole'&&body instanceof Uint8Array&&[8200,3896].includes(body.length);
		const part=whole&&body.length===8200,prepare=op==='prepare'||(whole&&!part),auth=op==='auth-begin',cancel=op==='cancel',result=op==='commit'||op==='status';
		if(pending||!(body instanceof Uint8Array)||!(whole||prepare&&body.length>8&&body.length<=8200||((auth||cancel||result)&&body.length===8))){throw Error('Invalid restore request');}
		const controller=new AbortController();pending=controller;const timer=setTimeout(()=>controller.abort(),120000);
		let response=null,reader=null,data=null;
		try{
			const r=response=await fetch('/api/v1/history-restore-'+op,{method:'POST',headers:{'Content-Type':'application/octet-stream','X-KeyCore-CSRF':csrf},body,credentials:'same-origin',mode:'same-origin',cache:'no-store',redirect:'error',referrerPolicy:'same-origin',signal:controller.signal});
			const length=r.headers.get('Content-Length'),n=Number(length);if(controller.signal.aborted||r.status!==200||r.headers.get('Content-Type')!=='application/octet-stream'||length!==String(n)||!(prepare&&n>=112&&n<=832&&(n-32)%40===0||auth&&n===4||cancel&&n===0||(part||result)&&n===1)){throw Error('Invalid restore response');}
			// 宣言長を上限に逐次受信し、余分な本文や途中切断を拒否する。
			data=new Uint8Array(n);let offset=0;
			if(r.body){
				reader=r.body.getReader();
				for(;;){
					if(controller.signal.aborted){throw Error('Restore response aborted');}
					const {done,value}=await reader.read();
					if(controller.signal.aborted){throw Error('Restore response aborted');}
					if(done){break;}
					if(!(value instanceof Uint8Array)||value.length>n-offset){throw Error('Invalid restore length');}
					data.set(value,offset);offset+=value.length;
				}
			}
			if(controller.signal.aborted||offset!==n){throw Error('Invalid restore length');}
			const out=data;data=null;return out;
		}catch(e){
			controller.abort();
			// 不正応答の残りは読み込まない。取消失敗で元の例外を上書きしない。
			if(reader){reader.cancel().catch(()=>{});}else if(response?.body){response.body.cancel().catch(()=>{});}
			throw e;
		}finally{if(data){data.fill(0);}if(reader){reader.releaseLock();}clearTimeout(timer);pending=null;body.fill(0);}
	}
	request.abort=()=>{if(pending)pending.abort();};return request;
}
// 操作番号は外部認証トークンではない。結果不明時は照会だけを許可し、確定を再送しない。
function createHistoryRestoreClient(request,reauthenticate){
	if(typeof request!=='function'||typeof reauthenticate!=='function'){throw Error('Invalid restore transport');}
	let active=true,busy=false,stage='idle',view=null,id=0n;
	const uint32=n=>Number.isInteger(n)&&n>=0&&n<=0xffffffff;
	function begin(...stages){if(!active||busy||!stages.includes(stage)){throw Error('Restore unavailable');}busy=true;}
	function current(){if(!active){throw Error('Stale restore session');}}
	function clear(next){view=null;id=0n;stage=next;}
	async function post(op,body){let r;try{current();r=await request(op,body);current();if(!(r instanceof Uint8Array)){throw Error('Invalid restore response');}return r;}catch(e){if(r instanceof Uint8Array)r.fill(0);throw e;}finally{body.fill(0);}}
	function target(){const b=new Uint8Array(8);new DataView(b.buffer).setBigUint64(0,id,true);return b;}
	function result(data){try{if(data.length!==1||data[0]<1||data[0]>10){throw Error('Invalid restore result');}const code=data[0];if(code===1){stage='pending';}else{clear(code===10?'retired':'idle');}return code;}finally{data.fill(0);}}
	async function prepare(revision,destination,encrypted){
		if(!uint32(revision)||!revision||!uint32(destination)||!(encrypted instanceof Uint8Array)||!encrypted.length||encrypted.length>8192||!(encrypted[0]&128)){throw Error('Invalid encrypted restore data');}
		begin('idle');stage='retired';let r;
		try{const body=new Uint8Array(8+encrypted.length),v=new DataView(body.buffer);v.setUint32(0,revision,true);v.setUint32(4,destination,true);body.set(encrypted,8);r=await post('prepare',body);view=decodeHistoryRestorePreview(r,revision,destination);id=view.id;stage='reserved';return view;}
		finally{if(r)r.fill(0);busy=false;}
	}
	async function prepareWhole(revision,encrypted){
		if(!uint32(revision)||!revision||!(encrypted instanceof Uint8Array)||encrypted.length!==20272||
			encrypted[0]!==128||encrypted[5]!==1||encrypted[6]!==1)throw Error('Invalid encrypted whole restore');
		begin('idle');stage='retired';let r;
		try{
			for(let offset=0;offset<encrypted.length;offset+=8192){
				const part=encrypted.subarray(offset,offset+8192),body=new Uint8Array(part.length+8),v=new DataView(body.buffer);
				v.setUint32(0,revision,true);v.setUint32(4,offset,true);body.set(part,8);
				r=await post('whole',body);
				if(offset+part.length<encrypted.length){
					if(r.length!==1||r[0]!==1+offset/8192)throw Error('Bad upload acknowledgement');
					r.fill(0);r=null;
				}
			}
			view=decodeHistoryRestorePreview(r,revision,0,true);id=view.id;stage='reserved';return view;
		}finally{if(r)r.fill(0);busy=false;}
	}
	async function authenticate(selected){
		if(selected!==view||!view){throw Error('Invalid restore selection');}begin('reserved');stage='cancelOnly';let r;
		try{r=await post('auth-begin',target());if(r.length!==4){throw Error('Invalid restore challenge');}const attempt=new DataView(r.buffer,r.byteOffset,r.byteLength).getUint32(0,true);r.fill(0);if(!attempt||!await reauthenticate(attempt)){return false;}current();stage='authorized';return true;}
		finally{if(r)r.fill(0);busy=false;}
	}
	async function commit(selected,confirmed){
		if(selected!==view||!view||confirmed!==true){throw Error('Restore confirmation required');}begin('authorized');stage='uncertain';
		try{return result(await post('commit',target()));}finally{busy=false;}
	}
	async function status(){begin('pending','uncertain');stage='uncertain';try{return result(await post('status',target()));}finally{busy=false;}}
	async function cancel(){begin('reserved','authorized','cancelOnly');stage='uncertain';let r;try{r=await post('cancel',target());if(r.length){throw Error('Invalid cancellation');}clear('idle');}finally{if(r)r.fill(0);busy=false;}}
	return {prepare,prepareWhole,authenticate,commit,status,cancel,state:()=>stage,invalidate(){active=false;clear('retired');if(typeof request.abort==='function')request.abort();}};
}
// 信頼済みSecure画面から受け取った確定一覧と暗号化転送を使用する。ファイルの復号・個体確認・事前バックアップは呼出し側が担当する。
function mountHistoryRestore(root,client,revision,entries,prepareTransfer,onClose=null,canPrepare=()=>true,whole=false){
	if(typeof whole!=='boolean'||(whole&&typeof client.prepareWhole!=='function'))throw Error('Invalid restore scope');
	if(!Number.isInteger(revision)||revision<=0||revision>0xffffffff||!Array.isArray(entries)||!entries.length||entries.length>10||typeof prepareTransfer!=='function'||typeof canPrepare!=='function'||client.state()!=='idle'){throw Error('Invalid restore context');}
	const rows=entries.map(x=>Object.freeze({id:x.id,flags:x.flags,name:x.name}));entries=null;
	if(rows.some(x=>!Number.isInteger(x.id)||x.id<=0||x.id>0xffffffff||!Number.isInteger(x.flags)||x.flags<0||x.flags>15||typeof x.name!=='string')||new Set(rows.map(x=>x.id)).size!==rows.length){throw Error('Invalid restore entries');}
	const doc=root.ownerDocument,el=(tag,text='')=>{const e=doc.createElement(tag);e.textContent=text;return e;};
	const destination=el('select'),label=el('label','復元先 '),prepare=el('button','復元候補を取得'),status=el('p','復元先を明示的に選択してください。'),diff=el('ul'),confirm=el('input'),confirmation=el('label',' 上記の変更を確認しました'),auth=el('button','再認証'),commit=el('button','物理承認後に確定'),cancel=el('button','予約を取消'),check=el('button','結果確認');
	const describe=x=>((x.flags&1)?'プロファイル':'履歴')+' #'+x.id+' '+(x.name||'（名称なし）')+((x.flags&2)?' [現用]':'')+((x.flags&4)?' [保護]':'')+((x.flags&8)?' [復帰必須]':'');
	function option(value,text){const o=el('option',text);o.value=String(value);destination.append(o);}
	destination.setAttribute('aria-label','復元先');option('','選択してください');if(whole){option('all','キーボードの全履歴・全プロファイルを置換');}else{option(0,'空き枠に追加');for(const x of rows){if(!(x.flags&14))option(x.id,'上書き：'+describe(x));}}destination.value='';label.append(destination);confirm.type='checkbox';confirmation.append(confirm);
	const close=typeof onClose==='function'?el('button','復元画面を終了'):null;const controls=[prepare,auth,commit,cancel,check];if(close)controls.push(close);
	for(const b of controls)b.type='button';status.setAttribute('role','status');
	root.replaceChildren(el('h2',whole?'キーボードの全履歴を復元':'単一履歴の復元'),el('p','改訂 '+revision+'。現用・保護・復帰必須の項目は上書きできません。事前バックアップと個体確認が必要です。'),label,prepare,status,diff,confirmation,auth,commit,cancel,check);
	if(close)root.append(close);
	let active=true,busy=false,done=false,view=null,matched=false;
	function target(){if(whole)return destination.value==='all'?0:null;if(destination.value==='')return null;const id=Number(destination.value);return String(id)===destination.value&&(id===0||rows.some(x=>x.id===id&&!(x.flags&14)))?id:null;}
	function sync(){const s=client.state(),locked=!active||busy||done;destination.disabled=locked||s!=='idle';prepare.disabled=destination.disabled||target()===null||!canPrepare();confirm.disabled=locked||!matched||s!=='reserved';auth.disabled=confirm.disabled||!confirm.checked;commit.disabled=locked||!matched||!confirm.checked||s!=='authorized';cancel.disabled=locked||!['reserved','authorized','cancelOnly'].includes(s);check.disabled=locked||!['pending','uncertain'].includes(s);if(close)close.disabled=!active||busy||s!=='idle';}
	// 画面の終了時は取得済み名称・差分・転送処理への参照を手放す。GC内部の完全消去は保証しない。
	function release(){view=null;matched=false;rows.length=0;prepareTransfer=null;confirm.checked=false;diff.replaceChildren();destination.replaceChildren();destination.value='';}
	function finish(message){done=true;release();status.textContent=message;}
	function clear(){
		if(!active)return;active=false;release();status.textContent='';destination.onchange=confirm.onchange=null;destination.disabled=confirm.disabled=true;
		for(const b of controls){b.disabled=true;b.onclick=null;}
		try{client.invalidate();}finally{root.replaceChildren();}
	}
	async function run(task,failure){if(!active||busy||done)return;busy=true;sync();try{await task();}catch(e){if(active)failure();}finally{busy=false;if(active)sync();}}
	function show(v){
		matched=Boolean(v.whole)===whole&&v.before.length===rows.length&&v.before.every(x=>rows.some(y=>x.id===y.id&&x.flags===y.flags&&x.name===y.name));
		if(!matched){status.textContent='取得済みの一覧と差分が一致しません。予約を取消し、一覧を再取得してください。';return;}
		diff.append(el('li','有効データ '+v.beforeBytes+' → '+v.afterBytes+' B / 履歴 '+v.history+'枠 / プロファイル '+v.profiles+'枠'));
		if(whole)diff.append(el('li','置換後の上限：履歴 '+v.afterHistory+'枠 / プロファイル '+v.afterProfiles+'枠。収録されていない履歴・プロファイルは削除されます。'));
		for(const x of v.before){const y=v.after.find(z=>z.id===x.id);diff.append(el('li',whole&&!y?'削除：'+describe(x):x.id===v.destination?'上書き：'+describe(x)+' → '+describe(y):'維持：'+describe(x)));}
		for(const x of v.after){if(!v.before.some(y=>y.id===x.id))diff.append(el('li','追加：'+describe(x)));}
		status.textContent='差分を確認し、再認証してください。予約には期限があります。';
	}
	function result(code){if(code===1){status.textContent='保存中。確定を再送せず結果を確認してください。';return;}finish(code===2?'保存完了。確定一覧を再取得してください。':code===3?'変更なし。確定一覧を再取得してください。':'未完了・結果不明 ('+code+')。再送せず本体を確認してください。');}
	function unknown(){status.textContent='通信失敗。確定を再送せず結果を確認してください。';}
	destination.onchange=confirm.onchange=sync;
	prepare.onclick=()=>{if(prepare.disabled)return;const id=target();if(id===null)return;return run(async()=>{let cipher;try{status.textContent='暗号化転送を準備中。';cipher=await prepareTransfer(revision,id);if(!active)return;const prepared=whole?await client.prepareWhole(revision,cipher):await client.prepare(revision,id,cipher);if(active){view=prepared;show(view);}}finally{if(cipher instanceof Uint8Array)cipher.fill(0);}},()=>{if(client.state()==='idle'){status.textContent='復元元の準備に失敗しました。入力を確認してください。';}else{finish('予約結果不明。再送せず確定一覧と接続を確認してください。');}});};
	auth.onclick=()=>{if(auth.disabled)return;return run(async()=>{const ok=await client.authenticate(view);if(active)status.textContent=ok?'再認証済み。新しい物理承認を行ってから確定してください。':'再認証失敗。予約を取消してください。';},()=>{status.textContent='再認証失敗。予約を取消してください。';});};
	commit.onclick=()=>{if(commit.disabled)return;return run(async()=>{const code=await client.commit(view,true);if(active)result(code);},unknown);};
	check.onclick=()=>{if(check.disabled)return;return run(async()=>{const code=await client.status();if(active)result(code);},unknown);};
	cancel.onclick=()=>{if(cancel.disabled)return;return run(async()=>{await client.cancel();if(active)finish('予約を取消しました。確定一覧を再取得してください。');},unknown);};
	// 未確定の予約や保存結果が残る場合は所有者画面への通常復帰を許さない。
	if(close)close.onclick=()=>{if(close.disabled||!active||busy||client.state()!=='idle')return;clear();onClose();};
	sync();return {clear,refresh:sync};
}
// ファイルの復号はPC内だけで行い、信頼済み転送Portと個体・事前バックアップの確認を必須にする。
function mountHistoryRestoreFromBackup(root,client,revision,entries,{cryptoAdapter,isCurrent,encryptEntry,whole=false,backupProof=null},onClose){
	// Whole replacement always requires a separately selected, encrypted fallback.
	// Existing single-entry sessions may instead supply their previously verified proof on the device.
	if((whole||backupProof!==null)&&(!backupProof||typeof backupProof.encryptPrevious!=='function'||typeof backupProof.verify!=='function'))throw Error('Missing fallback verification');
	if(typeof whole!=='boolean')throw Error('Invalid restore scope');
	if(!cryptoAdapter||typeof cryptoAdapter.prepareHistoryRestoreTransfer!=='function'||typeof isCurrent!=='function'||typeof encryptEntry!=='function'||typeof onClose!=='function'||!Number.isInteger(cryptoAdapter.MAX_CIPHER)||cryptoAdapter.MAX_CIPHER<=0||cryptoAdapter.MAX_CIPHER>3*1024*1024||!Number.isInteger(cryptoAdapter.MAX_KEY)||cryptoAdapter.MAX_KEY<=0||cryptoAdapter.MAX_KEY>1024*1024){throw Error('Invalid restore backup context');}
	const doc=root.ownerDocument,el=(tag,text='')=>{const e=doc.createElement(tag);e.textContent=text;return e;};
	const fields=el('fieldset'),cipherFile=el('input'),method=el('select'),keyFile=el('input'),password=el('input'),source=el('input'),panel=el('section');
	cipherFile.type=keyFile.type='file';password.type='password';password.autocomplete='off';source.type='number';source.min='1';source.max='4294967295';source.step='1';
	for(const [value,text] of [['passphrase','バックアップ用パスフレーズ'],['key','秘密鍵ファイル']]){const option=el('option',text);option.value=value;method.append(option);}method.value='passphrase';keyFile.disabled=true;
	function label(text,input){const l=el('label',text+' ');input.setAttribute('aria-label',text);l.append(input);return l;}
	fields.append(el('legend','復元元の暗号化バックアップ'),label('バックアップファイル',cipherFile),label('復号方法',method),label('秘密鍵ファイル',keyFile),label('復号用パスフレーズ',password),whole?el('p','対象はキーボードの全履歴・全プロファイルだけです。台帳やManager設定は変更されません。'):label('復元元の世代ID',source),el('p',whole?'現在の全履歴と一致する事前バックアップが必要です。復号鍵やパスフレーズを本体に送信しません。':'オフライン復旧画面で世代IDを確認してください。復号鍵やパスフレーズを本体に送信しません。'));
	const previousFile=el('input'),previousPassword=el('input'),previousKey=el('input');
	previousFile.type=previousKey.type='file';previousPassword.type='password';previousPassword.autocomplete='off';
	if(backupProof)fields.append(el('p','取り消し用に、現在の保存内容と一致する暗号化ファイルを別途選択してください。空き枠への追加・全置換には全履歴、単一上書きには対象の世代が必要です。'),
		label('復帰用の暗号化ファイル',previousFile),label('復帰用パスフレーズ',previousPassword),label('復帰用秘密鍵（鍵方式の場合）',previousKey));
	let active=true,inner=null,cancelRead=null;
	function erase(){cipherFile.value=keyFile.value=password.value=previousFile.value=previousPassword.value=previousKey.value='';}
	function clear(){if(!active)return;active=false;if(cancelRead)cancelRead();erase();source.value='';fields.disabled=true;for(const e of [cipherFile,method,keyFile,password,source,previousFile,previousPassword,previousKey])e.oninput=e.onchange=null;if(inner)inner.clear();root.replaceChildren();}
	const validFile=(file,max)=>!!file&&Number.isInteger(file.size)&&file.size>0&&file.size<=max;
	const validSource=()=>{const id=Number(source.value);return Number.isInteger(id)&&id>0&&id<=0xffffffff&&String(id)===source.value;};
	function fallbackReady(){return !backupProof||validFile(previousFile.files?.[0],cryptoAdapter.MAX_CIPHER)&&
		(previousKey.files?.[0]?validFile(previousKey.files[0],cryptoAdapter.MAX_KEY):previousPassword.value.length>0);}
	function canPrepare(){return active&&!fields.disabled&&fallbackReady()&&(whole||validSource())&&validFile(cipherFile.files?.[0],cryptoAdapter.MAX_CIPHER)&&(method.value==='passphrase'&&password.value.length>0||method.value==='key'&&validFile(keyFile.files?.[0],cryptoAdapter.MAX_KEY));}
	const refresh=()=>{if(inner)inner.refresh();};
	method.onchange=()=>{if(!active||fields.disabled)return;keyFile.value=password.value='';keyFile.disabled=method.value!=='key';refresh();};
	for(const e of [cipherFile,keyFile,password,source,previousFile,previousPassword,previousKey])e.onchange=e.oninput=refresh;
	// Blobを一括確保せず宣言長まで読む。終了・失効・不一致時は読取りを中止する。
	async function read(file,max,current){
		if(!validFile(file,max)||!current())throw Error('Invalid backup file');
		const size=file.size,data=new Uint8Array(size),reader=file.stream().getReader();let offset=0,complete=false,cancelled=false;
		const stop=()=>{if(!cancelled){cancelled=true;data.fill(0);reader.cancel().catch(()=>{});}};
		cancelRead=stop;
		try{
			for(;;){
				if(!current())throw Error('Stale backup selection');
				const {done,value}=await reader.read();
				try{
					if(cancelled||!current())throw Error('Stale backup selection');
					if(done)break;
					if(!(value instanceof Uint8Array)||!value.length||value.length>size-offset)throw Error('Invalid backup length');
					data.set(value,offset);offset+=value.length;
				}finally{if(value instanceof Uint8Array)value.fill(0);}
			}
			if(offset!==size)throw Error('Invalid backup length');
			complete=true;return data;
		}finally{if(!complete)stop();cancelRead=null;reader.releaseLock();}
	}
	async function prepare(r,d){
		if(!canPrepare())throw Error('Restore unavailable');fields.disabled=true;
		const file=cipherFile.files?.[0],key=keyFile.files?.[0],mode=method.value,passphrase=password.value,entryId=whole?undefined:Number(source.value);
		const fallback=previousFile.files?.[0],fallbackKey=previousKey.files?.[0],fallbackPassword=previousPassword.value;erase();
		let cipher=null,keyData=null,transfer=null,prepared=false;
		const current=(revision,destination)=>active&&revision===r&&destination===d&&isCurrent(revision,destination)===true;
		try{
			if((whole?d!==0:!Number.isInteger(entryId)||entryId<=0||entryId>0xffffffff||String(entryId)!==source.value)||!['passphrase','key'].includes(mode)||!current(r,d))throw Error('Invalid backup selection');
			if(backupProof){
				let prior=null,priorKey=null,proof=null;
				try{
					prior=await read(fallback,cryptoAdapter.MAX_CIPHER,()=>current(r,d));
					if(fallbackKey)priorKey=await read(fallbackKey,cryptoAdapter.MAX_KEY,()=>current(r,d));
					if(!current(r,d))throw Error('Stale fallback');
					proof=await cryptoAdapter.prepareHistoryRestoreTransfer({cipher:prior,method:fallbackKey?'key':'passphrase',
						passphrase:fallbackPassword,keyData:priorKey,entryId:d||undefined,whole:d===0,revision:r,destination:d,
						isCurrent:current,encryptEntry:backupProof.encryptPrevious});
					if(!current(r,d)||!(proof instanceof Uint8Array)||proof[0]!==128||proof[5]!== (d?2:3)||
						(d?![2112,3232].includes(proof.length):proof.length!==20272)||proof.buffer===prior.buffer||
						(priorKey&&proof.buffer===priorKey.buffer)||await backupProof.verify(proof,r,d)!==true||!current(r,d))throw Error('Invalid fallback');
				}finally{for(const b of [prior,priorKey,proof])if(b instanceof Uint8Array)b.fill(0);}
			}
			cipher=await read(file,cryptoAdapter.MAX_CIPHER,()=>current(r,d));if(!current(r,d))throw Error('Stale backup selection');
			if(mode==='key'){keyData=await read(key,cryptoAdapter.MAX_KEY,()=>current(r,d));if(!current(r,d))throw Error('Stale backup selection');}
			transfer=await cryptoAdapter.prepareHistoryRestoreTransfer({cipher,method:mode,passphrase,keyData,entryId,whole,revision:r,destination:d,isCurrent:current,encryptEntry});
			if(!current(r,d)||!(transfer instanceof Uint8Array)||!transfer.length||(whole?transfer.length!==20272:transfer.length>8192)||!(transfer[0]&128)||transfer.buffer===cipher.buffer||(keyData&&transfer.buffer===keyData.buffer))throw Error('Invalid restore transfer');
			const result=transfer;transfer=null;prepared=true;return result;
		}finally{for(const b of [cipher,keyData,transfer]){if(b instanceof Uint8Array)b.fill(0);}if(active&&!prepared)fields.disabled=false;}
	}
	root.replaceChildren(fields,panel);
	try{inner=mountHistoryRestore(panel,client,revision,entries,prepare,()=>{clear();onClose();},canPrepare,whole);}catch(e){clear();throw e;}
	return {clear};
}
if(typeof module!=='undefined'&&module.exports){module.exports={decodeHistoryRestorePreview,createHistoryRestoreHttpRequest,createHistoryRestoreClient,mountHistoryRestore,mountHistoryRestoreFromBackup};}
