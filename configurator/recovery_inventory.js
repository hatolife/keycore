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
