// 復旧HTMLのローカルファイル読取り。画面ごとに所有し、別の操作を中断しない。
function createRecoveryFileReader(){
	let active=null;
	function cancel(kind){if(active&&(!kind||kind===active.kind))active.stop();}
	async function read(file,max,current,kind){
		const size=file?.size;
		if(active||!current()||!Number.isSafeInteger(size)||!Number.isSafeInteger(max)||size<=0||size>max){throw Error('invalid file');}
		const data=new Uint8Array(size),reader=file.stream().getReader();
		let offset=0,complete=false,cancelled=false;
		const stop=()=>{if(!cancelled){cancelled=true;data.fill(0);reader.cancel().catch(()=>{});}};
		active={kind,stop};
		try{
			for(;;){
				if(!current()){throw Error('closed');}
				const {done,value}=await reader.read();
				try{
					if(cancelled||!current()){throw Error('closed');}
					if(done){break;}
					if(!(value instanceof Uint8Array)||!value.length||value.length>size-offset){throw Error('invalid file');}
					data.set(value,offset);offset+=value.length;
				}finally{if(value instanceof Uint8Array){value.fill(0);}}
			}
			if(offset!==size){throw Error('invalid file');}
			complete=true;return data;
		}finally{if(!complete){stop();}active=null;reader.releaseLock();}
	}
	return {read,cancel};
}

// 失効進捗専用の固定長形式。台帳の厳格検証済み内容全体に拘束する。
const RecoveryRevocationProgress=(()=>{
	const codes=['pending','checking','confirmed','deferred','unknown'], header=40, entry=17;
	const MAX_BYTES=header+1024*entry, fail=()=>{throw Error('失効進捗の形式・対象が不正です。');};
	const hex=data=>Array.from(data,b=>b.toString(16).padStart(2,'0')).join('');
	async function fingerprint(inventory){
		const raw=new TextEncoder().encode(JSON.stringify(inventory));
		try{return new Uint8Array(await crypto.subtle.digest('SHA-256',raw));}finally{raw.fill(0);}
	}
	function decode(data){
		if(!(data instanceof Uint8Array)||data.length<header||data.length>MAX_BYTES||data[0]!==75||data[1]!==67||data[2]!==82||data[3]!==86||data[4]!==1||data[5]!==0){fail();}
		const count=data[6]+256*data[7];if(count>1024||data.length!==header+entry*count){fail();}
		let previous='';const states=new Map();
		for(let i=0;i<count;++i){const off=header+i*entry,id=hex(data.subarray(off,off+16)),code=data[off+16];if(id<=previous||code<1||code>=codes.length){fail();}previous=id;states.set(id,codes[code]);}
		return {fingerprint:hex(data.subarray(8,header)),states};
	}
	function check(inventory,states){
		const items=new Map(inventory.items.map(item=>[item.id,item]));
		if(!(states instanceof Map)||states.size>items.size){fail();}
		for(const [id,state] of states){const item=items.get(id);if(!item||typeof id!=='string'||!/^[0-9a-f]{32}$/.test(id)||codes.indexOf(state)<=0||(state==='confirmed'&&['fido-pin','manager-pin'].includes(item.kind))){fail();}}
	}
	async function encode(inventory,states){
		check(inventory,states);const entries=[...states].sort(([a],[b])=>a<b?-1:a>b?1:0);
		const digest=await fingerprint(inventory),out=new Uint8Array(header+entry*entries.length);
		out.set([75,67,82,86,1,0,entries.length&255,entries.length>>>8]);out.set(digest,8);digest.fill(0);
		for(let i=0;i<entries.length;++i){const [id,state]=entries[i],off=header+i*entry;for(let j=0;j<16;++j){out[off+j]=parseInt(id.slice(j*2,j*2+2),16);}out[off+16]=codes.indexOf(state);}
		return out;
	}
	async function restore(inventory,data){
		const decoded=decode(data),digest=await fingerprint(inventory);
		try{if(decoded.fingerprint!==hex(digest)){fail();}check(inventory,decoded.states);return decoded.states;}finally{digest.fill(0);}
	}
	return Object.freeze({MAX_BYTES,decode,encode,restore});
})();
// 個体IDがある記録は表示名を無視してまとめる。不明記録を既知個体に混ぜない。
function recoveryDeviceGroups(inventory){
	const groups=new Map(),v4=inventory.version===4;
	for(const item of inventory.items){
		const id=v4&&Object.hasOwn(inventory.device_ids,item.id)?inventory.device_ids[item.id]:null;
		const key=v4?(id?'id:'+id:'name:'+item.device):item.device;
		if(!groups.has(key)){groups.set(key,{id,names:new Set(),items:[]});}
		const group=groups.get(key);group.names.add(item.device);group.items.push(item);
	}
	return groups;
}
// 復号・形式検証済みの台帳から、手動失効の対応一覧を作成する。実サービスへの操作は行わない。
function renderRecoveryRevocation(root, inventory, adapter=null){
	root.replaceChildren();
	const doc=root.ownerDocument, states=new Map(), scopes=new Map();
	const reader=createRecoveryFileReader();
	let disposed=false, revision=0, busy=false, url=null, clearInputs=()=>{}, clearOutput=()=>{};
	const element=(tag,value)=>{const e=doc.createElement(tag);e.textContent=value;return e;};
	const labels={pending:'未対応',checking:'確認中',confirmed:'サービス側失効確認済み（利用者申告）',deferred:'保留',unknown:'確認不能'};
	const passkeys=new Set(['fido2-discoverable','fido2-nondiscoverable','u2f']);
	const pins=new Set(['fido-pin','manager-pin']);
	// 公式文書で確認した固定URLのみを使用する。台帳の文字列をURLに連結しない。
	const google=['Google アカウント','https://myaccount.google.com/signinoptions/passkeys','https://support.google.com/accounts/answer/13548313?hl=ja'];
	const github=['GitHub','https://github.com/settings/security','https://docs.github.com/en/authentication/authenticating-with-a-passkey/managing-your-passkeys'];
	const official=new Map([['google.com',google],['accounts.google.com',google],['github.com',github]]);
	function officialLink(label,url){const a=element('a',label+'（'+new URL(url).hostname+'）');a.href=url;a.target='_blank';a.rel='noopener noreferrer';a.referrerPolicy='no-referrer';return a;}
	const groups=recoveryDeviceGroups(inventory),v4=inventory.version===4;
	const title=element('h3','盗難・紛失時の対応一覧');
	const warning=element('p','台帳は過去の記録です。最終確認日時が新しくても未収録のパスキー・non-discoverable・U2F等があり得ます。'+(v4?'個体IDは台帳上の記録であり、本人性を証明しません。個体ID不明の記録は同じ機器名でも既知個体に含めません。':'同じ機器名の別個体は区別できません。')+'登録先・対象鍵・代替認証手段をサービス側で照合してください。');
	const select=doc.createElement('select');select.setAttribute('aria-label',v4?'紛失機器の個体IDまたは表示名':'紛失機器の表示名');
	const none=element('option',v4?'個体IDまたは不明機器名を選択':'機器名を選択');none.value='';select.append(none);
	for(const [key,group] of groups){
		const names=[...group.names].join(' / '),label=v4?(group.id?'個体ID: '+group.id:'個体ID不明')+' / 機器名: '+names:names;
		const option=element('option',label);option.value=key;select.append(option);
	}
	const scope=doc.createElement('div'), body=doc.createElement('div');
	const filter=doc.createElement('input'),filterLabel=element('label','');filter.type='checkbox';filterLabel.hidden=true;
	filterLabel.append(filter,doc.createTextNode('失効確認済みを隠す'));
	root.append(title,warning,element('p','本体の初期化・削除だけではサービス側の失効になりません。確認済みリンクだけを候補として表示します。登録先とアカウントを確認してから利用者自身で開いてください。未対応の登録先は既知の公式サイトを別途開いてください。保存しない進捗は画面を閉じると操作状態を破棄します。ブラウザの完全消去は保証しません。'),select,filterLabel,scope,body);

	function invalidate(){++revision;reader.cancel();if(url!==null){URL.revokeObjectURL(url);url=null;}clearOutput();}
	function dispose(){disposed=true;invalidate();states.clear();scopes.clear();groups.clear();clearInputs();root.replaceChildren();}
	// 個体ごとの表示範囲を台帳ID単位で保持する。個体ID不明の候補も手動で選択できる。
	function showScope(){
		scope.replaceChildren();
		const device=select.value,group=groups.get(device);if(!group){return;}
		const items=group.items;
		if(!scopes.has(device)){scopes.set(device,new Set(items.map(i=>i.id)));}
		const selected=scopes.get(device), details=doc.createElement('details'), summary=element('summary',''), list=doc.createElement('div');
		const update=()=>{summary.textContent='対象候補の絞り込み（'+selected.size+' / '+items.length+'件表示）';show();};
		const all=element('button','全候補を表示'), none=element('button','全候補を非表示');all.type=none.type='button';
		const live=()=>!disposed&&root.contains(details)&&select.value===device;
		const checks=[];
		for(const item of items){
			const label=doc.createElement('label'), check=doc.createElement('input');check.type='checkbox';check.checked=selected.has(item.id);
			check.setAttribute('aria-label','候補を表示 '+item.id);
			label.append(check,doc.createTextNode([item.service||'登録先不明',item.rp_id,item.account,item.kind,item.display_label,item.id].filter(Boolean).join(' / ')));
			const row=doc.createElement('div');row.append(label);list.append(row);checks.push([item.id,check]);
			check.onchange=()=>{if(!live()){return;}if(check.checked){selected.add(item.id);}else{selected.delete(item.id);}update();};
		}
		all.onclick=()=>{if(!live()){return;}for(const [id,check] of checks){selected.add(id);check.checked=true;}update();};
		none.onclick=()=>{if(!live()){return;}selected.clear();for(const [,check] of checks){check.checked=false;}update();};
		details.append(summary,element('p','表示だけを絞り込みます。'+(group.id?'台帳の個体IDによる分類です。対象登録をサービス側で照合してください。':'同名の機器を自動識別するものではありません。')+'非表示項目の記録済み進捗も暗号化保存の対象になります。'),all,none,list);
		scope.append(details);update();
	}
	function show(){
		body.replaceChildren();
		const device=select.value,group=groups.get(device);if(!group){return;}
		const selected=scopes.get(device);
		const scoped=group.items.filter(i=>selected&&selected.has(i.id));
		const items=filter.checked?scoped.filter(i=>states.get(i.id)!=='confirmed'):scoped;
		if(!items.length){body.append(element('p',scoped.length?'絞り込み対象はすべて失効確認済み（利用者申告）です。':'表示対象の候補がありません。'));return;}
		const table=doc.createElement('table'), head=table.createTHead().insertRow(), rows=table.createTBody();
		for(const label of ['登録先・アカウント','認証方式・照合情報','手動対応','進捗']){head.append(element('th',label));}
		for(const item of items){
			const row=rows.insertRow(), pin=pins.has(item.kind), state=states.get(item.id)||'pending';
			row.append(element('td',[item.service,item.rp_id,item.account].filter(Boolean).join(' / ')||'不明'));
			const detail=row.insertCell();detail.append(element('div',item.kind+' / '+(item.display_label||'ラベル不明')),element('div','台帳ID: '+item.id));
			if(v4){detail.append(element('div','機器名: '+item.device),element('div','個体ID: '+(group.id||'不明')));}
			for(const [key,label] of [['registered_at','登録日時'],['last_verified_at','最終確認']]){const t=item.times[key];detail.append(element('div',label+': '+(t===null?'不明':t.value+' / '+t.confidence)));}
			detail.append(element('div','台帳上の存在状態: '+item.presence+'（現在の状態ではありません）'));
			const guidance=passkeys.has(item.kind)?'代替認証でログインし、必要なら新しい鍵を登録する。対象個体の登録だけを照合・削除し、他の鍵を残したまま旧登録が無効になったことを確認する。':pin?'本体用PINはサービス側の登録ではありません。紛失機器の各登録先で失効を行ってください。':'代替認証・復旧手段を確保し、サービス側で旧OTPシードを失効・再発行する。新しい設定で認証でき、旧設定が使えないことを確認する。';
			const help=row.insertCell();help.append(element('div',guidance));
			const known=passkeys.has(item.kind)?official.get(item.rp_id):null;
			if(known){help.append(element('div','台帳のRP IDから選んだ候補です。対象サービスとの一致を確認してください。'),officialLink(known[0]+' 認証設定',known[1]),officialLink(known[0]+' 公式手順',known[2]));}
			const progress=row.insertCell(), current=element('div',labels[state]);
			const choice=doc.createElement('select');choice.setAttribute('aria-label','失効進捗 '+item.id);
			for(const [value,label] of Object.entries(labels)){if(pin&&value==='confirmed'){continue;}const option=element('option',label);option.value=value;choice.append(option);}
			choice.value=state;
			const ack=doc.createElement('input');ack.type='checkbox';const label=element('label','');label.append(ack,doc.createTextNode('対象登録と代替認証を確認し、サービス側の失効を確認した'));
			const apply=element('button','失効進捗を記録');apply.type='button';
			const result=element('div','');result.setAttribute('aria-live','polite');
			choice.onchange=()=>{ack.checked=false;result.textContent='';};
			apply.onclick=()=>{
				if(disposed||!root.contains(apply)||select.value!==device){return;}
				const next=choice.value;
				if(!Object.hasOwn(labels,next)||(next==='confirmed'&&(pin||!ack.checked))){result.textContent='サービス側の確認が必要です。';return;}
				if(next==='pending'){states.delete(item.id);}else{states.set(item.id,next);}invalidate();if(filter.checked&&next==='confirmed'){show();filter.focus();return;}current.textContent=labels[next];ack.checked=false;result.textContent='利用者申告を記録しました。';
			};
			progress.append(current,choice);if(!pin){progress.append(label);}progress.append(apply,result);
		}
		body.append(table);
	}
	select.onchange=()=>{if(!disposed&&root.contains(select)){filterLabel.hidden=!select.value;showScope();if(!select.value){show();}}};
	filter.onchange=()=>{if(!disposed&&root.contains(filter)){show();}};
	if(adapter&&typeof adapter.encryptProgress==='function'&&typeof adapter.decryptProgress==='function'){
		const panel=doc.createElement('fieldset');panel.append(element('legend','失効進捗の暗号化保存・再読込み'));
		panel.append(element('p','元の台帳と完全に一致する進捗だけを復元します。暗号文の完全性は申告内容や作成者の本人性、最新版であることを保証しません。既存の進捗を置き換える場合は明示確認が必要です。'));
		const input=(type,label)=>{const e=doc.createElement('input'), l=element('label',label+' ');e.type=type;e.autocomplete='off';e.spellcheck=false;l.append(e);panel.append(l);return e;};
		const pass=input('password','進捗ファイルのパスフレーズ'), again=input('password','保存用パスフレーズの再入力'), file=input('file','暗号化進捗ファイル'), ack=input('checkbox','現在の台帳への進捗置換を確認した');file.accept='.pgp,.gpg,application/octet-stream';
		const save=element('button','進捗を暗号化して保存'), load=element('button','進捗を復号して置換');save.type=load.type='button';
		const status=element('p',''), output=doc.createElement('div');status.setAttribute('aria-live','polite');panel.append(save,load,status,output);root.append(panel);
		clearInputs=()=>{pass.value=again.value=file.value='';ack.checked=false;};
		clearOutput=()=>{output.replaceChildren();ack.checked=false;status.textContent='';};
		function live(){return !disposed&&root.isConnected&&root.contains(panel);}
		async function run(importing){
			if(!live()||busy){return;}
			const password=pass.value, confirmation=again.value, selected=file.files[0], confirmed=ack.checked;
			invalidate();clearInputs();const expected=revision;
			const valid=()=>live()&&revision===expected;
			let plain=null,cipher=null;busy=true;save.disabled=load.disabled=true;status.textContent='処理中';
			try{
				if(importing){
					if(!confirmed){throw Error('confirmation required');}
					cipher=await reader.read(selected,adapter.MAX_CIPHER,valid);if(!valid()){return;}
					plain=await adapter.decryptProgress(cipher,password);if(!valid()){return;}
					const restored=await RecoveryRevocationProgress.restore(inventory,plain);if(!valid()){return;}
					states.clear();for(const [id,state] of restored){states.set(id,state);}show();status.textContent='利用者申告の進捗を置き換えました。';
				}else{
					if(!password||password!==confirmation){throw Error('password mismatch');}
					plain=await RecoveryRevocationProgress.encode(inventory,states);if(!valid()){return;}
					cipher=await adapter.encryptProgress(plain,password);if(!valid()){return;}
					if(!(cipher instanceof Uint8Array)||!cipher.length||cipher.length>adapter.MAX_CIPHER||cipher.buffer===plain.buffer){throw Error('invalid ciphertext');}
					url=URL.createObjectURL(new Blob([cipher],{type:'application/octet-stream'}));const a=element('a','keycore-revocation-progress.pgp');a.href=url;a.download=a.textContent;output.append(a);status.textContent='暗号化進捗を作成しました。';
				}
			}catch(_){if(valid()){status.textContent='進捗の暗号化または復元に失敗しました。';}}
			finally{if(plain instanceof Uint8Array){plain.fill(0);}if(cipher instanceof Uint8Array){cipher.fill(0);}busy=false;if(live()){save.disabled=load.disabled=false;}}
		}
		save.onclick=()=>run(false);load.onclick=()=>run(true);
	}else{root.append(element('p','暗号化進捗の保存・読込みは利用できません。'));}
	return dispose;
}
