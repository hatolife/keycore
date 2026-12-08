// 復号・形式検証済みの台帳から、手動失効の対応一覧を作成する。実サービスへの操作は行わない。
function renderRecoveryRevocation(root, inventory){
	root.replaceChildren();
	const doc=root.ownerDocument, states=new Map();
	const element=(tag,value)=>{const e=doc.createElement(tag);e.textContent=value;return e;};
	const labels={pending:'未対応',checking:'確認中',confirmed:'サービス側失効確認済み（利用者申告）',deferred:'保留',unknown:'確認不能'};
	const passkeys=new Set(['fido2-discoverable','fido2-nondiscoverable','u2f']);
	const pins=new Set(['fido-pin','manager-pin']);
	const devices=[...new Set(inventory.items.map(i=>i.device))];
	const title=element('h3','盗難・紛失時の対応一覧');
	const warning=element('p','台帳は過去の記録です。最終確認日時が新しくても未収録のパスキー・non-discoverable・U2F等があり得ます。同じ機器名の別個体は区別できません。登録先・対象鍵・代替認証手段をサービス側で照合してください。');
	const select=doc.createElement('select');select.setAttribute('aria-label','紛失機器の表示名');
	const none=element('option','機器名を選択');none.value='';select.append(none);
	for(const device of devices){const option=element('option',device);option.value=device;select.append(option);}
	const body=doc.createElement('div');
	root.append(title,warning,element('p','本体の初期化・削除だけではサービス側の失効になりません。リンクを台帳から生成せず、既知の公式サイトを別途開いて確認してください。進捗はこの画面内のみで保持し、閉じると操作状態を破棄します。ブラウザの完全消去は保証しません。'),select,body);
	function show(){
		body.replaceChildren();
		if(!select.value){return;}
		const items=inventory.items.filter(i=>i.device===select.value);
		const table=doc.createElement('table'), head=table.createTHead().insertRow(), rows=table.createTBody();
		for(const label of ['登録先・アカウント','認証方式・照合情報','手動対応','進捗']){head.append(element('th',label));}
		for(const item of items){
			const row=rows.insertRow(), pin=pins.has(item.kind), state=states.get(item.id)||'pending';
			row.append(element('td',[item.service,item.rp_id,item.account].filter(Boolean).join(' / ')||'不明'));
			const detail=row.insertCell();detail.append(element('div',item.kind+' / '+(item.display_label||'ラベル不明')),element('div','台帳ID: '+item.id));
			for(const [key,label] of [['registered_at','登録日時'],['last_verified_at','最終確認']]){const t=item.times[key];detail.append(element('div',label+': '+(t===null?'不明':t.value+' / '+t.confidence)));}
			detail.append(element('div','台帳上の存在状態: '+item.presence+'（現在の状態ではありません）'));
			const guidance=passkeys.has(item.kind)?'代替認証でログインし、必要なら新しい鍵を登録する。対象個体の登録だけを照合・削除し、他の鍵を残したまま旧登録が無効になったことを確認する。':pin?'本体用PINはサービス側の登録ではありません。紛失機器の各登録先で失効を行ってください。':'代替認証・復旧手段を確保し、サービス側で旧OTPシードを失効・再発行する。新しい設定で認証でき、旧設定が使えないことを確認する。';
			row.append(element('td',guidance));
			const progress=row.insertCell(), current=element('div',labels[state]);
			const choice=doc.createElement('select');choice.setAttribute('aria-label','失効進捗 '+item.id);
			for(const [value,label] of Object.entries(labels)){if(pin&&value==='confirmed'){continue;}const option=element('option',label);option.value=value;choice.append(option);}
			choice.value=state;
			const ack=doc.createElement('input');ack.type='checkbox';const label=element('label','');label.append(ack,doc.createTextNode('対象登録と代替認証を確認し、サービス側の失効を確認した'));
			const apply=element('button','失効進捗を記録');apply.type='button';
			const result=element('div','');result.setAttribute('aria-live','polite');
			choice.onchange=()=>{ack.checked=false;result.textContent='';};
			apply.onclick=()=>{
				if(!root.contains(apply)||select.value!==item.device){return;}
				const next=choice.value;
				if(!Object.hasOwn(labels,next)||(next==='confirmed'&&(pin||!ack.checked))){result.textContent='サービス側の確認が必要です。';return;}
				states.set(item.id,next);current.textContent=labels[next];ack.checked=false;result.textContent='利用者申告を記録しました。';
			};
			progress.append(current,choice);if(!pin){progress.append(label);}progress.append(apply,result);
		}
		body.append(table);
	}
	select.onchange=()=>{if(root.contains(select)){show();}};
}
