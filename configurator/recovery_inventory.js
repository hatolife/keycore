// 検証・復号済みの台帳を受け取り、表示だけを行う。通信・保存・復号は行わない。
function renderRecoveryInventory(root, inventory, onRecoveryChange=null){
	root.replaceChildren();
	if(inventory===null){ return; }
	if(![1,2,3].includes(inventory.version)||!Array.isArray(inventory.items)||inventory.items.length>1024){ throw new Error('invalid recovery inventory'); }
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
	const items=new Map(inventory.items.map(i=>[i.id,i]));
	const links=inventory.version===3?inventory.replacements:{};
	const incoming=new Map(Object.entries(links).map(([a,b])=>[b,a]));
	for(const item of inventory.items){
		const row=body.insertRow();
		const append=value=>row.append(element('td',value||'不明'));
		append([item.service,item.rp_id].filter(Boolean).join(' / '));
		append(item.account);
		append(`${item.kind} / ${item.device}`);
		append(`${sources[item.source]} / ${presence[item.presence]}`);
		const detail=row.insertCell();
		const disclosure=doc.createElement('details');
		disclosure.append(element('summary',item.display_label||'詳細'));
		for(const [key,label] of Object.entries(times)){
			const t=item.times[key];
			disclosure.append(element('div',`${label}: ${t===null?'不明':`${t.value}（${t.precision==='day'?'日付のみ':'UTC秒精度'} / ${sources[t.source]} / ${confidence[t.confidence]}）`}`));
		}
		if(item.kind==='fido-pin'||item.kind==='manager-pin'){disclosure.append(element('div',item.pin_configured===null?'PIN設定状態不明':item.pin_configured?'PIN設定あり':'PIN設定なし'));}
		if(item.comment){disclosure.append(element('div',`メモ: ${item.comment}`));}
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
	section.append(table);root.append(section);
}
