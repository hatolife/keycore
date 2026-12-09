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
