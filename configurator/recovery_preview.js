// 完全性検証済みの平文を受け取る復旧画面。暗号処理は信頼済みアダプターに委ねる。
function createRecoveryPreview(root, encryptSelection, publishCiphertext, onClear=()=>{}, onSelectionChange=()=>{}, progressCrypto=null){
	const doc=root.ownerDocument, view=doc.defaultView;
	let current=null, epoch=0, pending=null, disposed=false, refresh=()=>{}, disposeRevocation=()=>{};
	const element=(tag,value)=>{const e=doc.createElement(tag);e.textContent=value;return e;};
	function clear(){++epoch;disposeRevocation();disposeRevocation=()=>{};current=null;refresh=()=>{};if(pending){pending.fill(0);}root.replaceChildren();onClear();}
	function dispose(){clear();disposed=true;view.removeEventListener('pagehide',clear);}
	view.addEventListener('pagehide',clear);
	// 復号済みバッファの所有権を受け取り、成否にかかわらず消去する。
	function open(plaintext){
		clear();
		try{
			if(disposed){throw Error('復旧画面は終了しました。');}
			current=RecoveryBackup.offline.decode(plaintext);
			render();
		}catch(_){clear();throw Error('復旧文書を表示できません。');}
		finally{if(plaintext instanceof Uint8Array){plaintext.fill(0);}}
	}
	function render(){
		const session=epoch, source=current, choices=[];
		let historyEntry=null,historyCheck=null,selectionEpoch=0;
		const panel=doc.createDocumentFragment();
		panel.append(element('p','復号済みバックアップの確認画面です。実機への書込みは行いません。認証情報台帳から秘密鍵やPINを復元することはできません。'));
		const close=element('button','閉じる');close.type='button';close.onclick=()=>{if(epoch===session){clear();}};panel.append(close);
		for(const [kind,data] of Object.entries(source.sections)){
			const section=doc.createElement('section'), label=doc.createElement('label'), check=doc.createElement('input');
			check.type='checkbox';choices.push([kind,check]);
			label.append(check,doc.createTextNode(({keyboard:'キーマップ履歴',revision:'個別世代',inventory:'認証情報台帳'})[kind]));section.append(label);
			if(kind==='inventory'){
				const inventory=doc.createElement('div');renderRecoveryInventory(inventory,data);section.append(inventory);
				const revocation=doc.createElement('details');revocation.append(element('summary','盗難・紛失時の失効支援'));
				const revocationRoot=doc.createElement('div');disposeRevocation=renderRecoveryRevocation(revocationRoot,data,progressCrypto);revocation.append(revocationRoot);section.append(revocation);
			}else if(data.version===2){
				const history=RecoveryBackup.deviceHistory(data,kind==='revision'),list=doc.createElement('ul');
				if(kind==='keyboard'){
					section.append(element('p','確定改訂 '+history.revision+' / 履歴上限 '+history.history_limit+' / プロファイル上限 '+history.profile_limit));
					const scope=doc.createElement('label');scope.append(doc.createTextNode('履歴の範囲 '));
					historyEntry=doc.createElement('select');historyCheck=check;
					const all=element('option','全履歴・プロファイル');all.value='';historyEntry.append(all);
					for(const item of history.items){
						const option=element('option',(item.profile?'プロファイル ':'履歴 ')+item.id+' / '+item.name);option.value=String(item.id);historyEntry.append(option);
					}
					scope.append(historyEntry);section.append(scope);
				}
				for(const item of history.items){
					list.append(element('li',(item.profile?'プロファイル ':'履歴 ')+item.id+' / '+item.name+' / SS44 44キー・5層'+(item.active?' / 使用中':'')+(item.protected?' / 保護済み':'')+(item.recovery_required?' / 復帰必須':'')));
				}
				section.append(list,element('p','本体形式には保存日時・コメントは含まれません。'));
			}else{
				const list=doc.createElement('ul');
				for(const item of data.items){const map=RecoveryBackup.keymap(item.image);list.append(element('li','世代 '+item.id+' / '+item.name+' / '+item.saved_at+' / 機種 '+map.board+' / '+map.keys+'キー・'+map.layers+'層'+(item.id===data.active?' / 使用中':'')+(item.protected?' / 保護済み':'')+(item.comment?' / '+item.comment:'')));}
				section.append(list);
			}
			panel.append(section);
		}
		const action=element('button','選択範囲を暗号化して出力');action.type='button';action.disabled=true;
		const status=element('p','');status.setAttribute('role','status');
		const live=()=>epoch===session&&root.contains(action)&&!disposed;
		const selected=()=>choices.filter(([,check])=>check.checked).map(([kind])=>kind);
		const update=()=>{if(live()){if(historyEntry){historyEntry.disabled=!historyCheck.checked;}action.disabled=!!pending||!selected().length||typeof encryptSelection!=='function'||typeof publishCiphertext!=='function';}};
		const changed=()=>{++selectionEpoch;status.textContent='';if(pending){pending.fill(0);}update();onSelectionChange();};
		for(const [,check] of choices){check.onchange=changed;}
		if(historyEntry){historyEntry.onchange=changed;}
		action.onclick=async()=>{
			if(!live()||action.disabled||pending){return;}
			const kinds=selected();if(!kinds.length){return;}
			const selection=selectionEpoch,entryId=historyEntry&&historyCheck.checked&&historyEntry.value!==''?Number(historyEntry.value):null;
			const valid=()=>live()&&selection===selectionEpoch;
			status.textContent='暗号化中';let plain=null,cipher=null;
			try{
				plain=RecoveryBackup.offline.select(source,kinds,entryId);pending=plain;update();
				cipher=await encryptSelection(plain);
				if(!(cipher instanceof Uint8Array)||!cipher.length||cipher.length>3*1024*1024||cipher.buffer===plain.buffer){throw Error('invalid ciphertext');}
				// 出力先は同期的に暗号文をコピーする契約とする。
				if(valid()){publishCiphertext(cipher);if(valid()){status.textContent='暗号化出力を作成しました。';}}
			}catch(_){if(valid()){status.textContent='暗号化出力を作成できませんでした。';}}
			finally{
				if(plain){plain.fill(0);}
				if(cipher instanceof Uint8Array){cipher.fill(0);}
				if(pending===plain){pending=null;}refresh();
			}
		};
		panel.append(action,status);root.replaceChildren(panel);refresh=update;update();
	}
	return Object.freeze({open,clear,dispose});
}
