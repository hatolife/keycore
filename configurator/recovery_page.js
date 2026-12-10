// ローカルファイル操作だけを行う。復号・暗号化は固定版アダプターに委ねる。
function bindRecoveryPage(adapter){
	const $=id=>document.getElementById(id), text=(id,value)=>{$(id).textContent=value;};
	let epoch=0, outputEpoch=0, busy=false, opened=false, recipients=[], inspected=false, fileRead=null;
	const urls={download:[], 'key-download':[]};
	function revoke(id){for(const url of urls[id]){URL.revokeObjectURL(url);}urls[id]=[];$(id).replaceChildren();}
	function link(id,data,name,type){const url=URL.createObjectURL(new Blob([data],{type}));urls[id].push(url);const a=document.createElement('a');a.href=url;a.download=name;a.textContent=name;$(id).append(a);}
	function wipeRecipients(){for(const r of recipients){r.data.fill(0);}recipients=[];inspected=false;$("verified").checked=false;text('fingerprints','');}
	function clearOutput(){++outputEpoch;cancelFile('public');opened=false;wipeRecipients();$('public').value='';$('new-password').value=$('new-password-confirm').value='';$('ack').checked=false;text('output-status','');text('decrypt-status','');revoke('download');update();}
	function update(){$('input').disabled=busy;$('keygen').disabled=busy;$('output').disabled=busy||!opened;$('private').disabled=$('method').value!=='key';}
	function clear(){++epoch;cancelFile();preview.clear();for(const id of ['backup','private','unlock','key-name','key-password','key-password-confirm']){$(id).value='';}for(const id of ['decrypt-status','key-status']){text(id,'');}revoke('key-download');update();}
	// ページが所有する読取りを取り消し、読込み途中のコピーを消去する。
	function cancelFile(kind){if(fileRead&&(!kind||kind===fileRead.kind)){fileRead.stop();}}
	async function read(file,max,current,kind){
		const size=file?.size;
		if(!current()||!Number.isSafeInteger(size)||size<=0||size>max){throw Error('invalid file');}
		const data=new Uint8Array(size),reader=file.stream().getReader();
		let offset=0,complete=false,cancelled=false;
		const stop=()=>{if(!cancelled){cancelled=true;data.fill(0);reader.cancel().catch(()=>{});}};
		fileRead={kind,stop};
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
		}finally{if(!complete){stop();}fileRead=null;reader.releaseLock();}
	}
	function begin(){if(busy){return false;}busy=true;update();return true;}
	function end(){busy=false;update();}
	const progressCrypto=typeof adapter.encryptProgress==='function'&&typeof adapter.decryptProgress==='function'?{
		MAX_CIPHER:adapter.MAX_CIPHER,
		async encryptProgress(plain,password){if(!begin()){throw Error('busy');}try{return await adapter.encryptProgress(plain,password);}finally{end();}},
		async decryptProgress(cipher,password){if(!begin()){throw Error('busy');}try{return await adapter.decryptProgress(cipher,password);}finally{end();}}
	}:null;
	const preview=createRecoveryPreview($('preview'),async plain=>{
		if(!opened||!inspected&&$('public').files.length||recipients.length&&!$('verified').checked||!$('ack').checked||!begin()){throw Error('confirmation required');}
		const revision=outputEpoch, pass=$('new-password').value, confirm=$('new-password-confirm').value, keys=recipients.map(r=>({fingerprint:r.fingerprint,data:r.data.slice()}));
		$('new-password').value=$('new-password-confirm').value='';$('ack').checked=false;revoke('download');
		try{if(pass!==confirm||(!keys.length&&!pass)){throw Error('invalid recovery methods');}const cipher=await adapter.encrypt(plain,keys,pass||null);if(revision!==outputEpoch){cipher.fill(0);throw Error('closed');}return cipher;}
		finally{for(const r of keys){r.data.fill(0);}end();}
	},cipher=>{if(!opened){throw Error('closed');}link('download',cipher,'keycore-partial-backup.pgp','application/octet-stream');},clearOutput,()=>{++outputEpoch;cancelFile('public');$('ack').checked=false;revoke('download');},progressCrypto);
	$('clear').onclick=clear;window.addEventListener('pagehide',clear);
	$('method').onchange=()=>{$('private').value='';$('unlock').value='';update();};
	$('decrypt').onclick=async()=>{
		if(!begin()){return;}const session=++epoch;preview.clear();
		const file=$('backup').files[0],method=$('method').value,keyFile=$('private').files[0],password=$('unlock').value;let cipher=null,key=null,plain=null;
		$('backup').value=$('private').value=$('unlock').value='';text('decrypt-status','復号中');
		const current=()=>session===epoch;
		try{cipher=await read(file,adapter.MAX_CIPHER,current,'decrypt');if(!current()){return;}if(method==='key'){key=await read(keyFile,adapter.MAX_KEY,current,'decrypt');}if(!current()){return;}plain=await adapter.decrypt(cipher,method,password,key);if(session!==epoch){return;}preview.open(plain);opened=true;text('decrypt-status','完全性と文書形式を検証しました。作成者の本人性は未確認です。');}
		catch(_){if(session===epoch){preview.clear();text('decrypt-status','復号または形式検証に失敗しました。');}}
		finally{if(cipher){cipher.fill(0);}if(key){key.fill(0);}if(plain){plain.fill(0);}end();}
	};
	$('public').onchange=()=>{++outputEpoch;cancelFile('public');wipeRecipients();$('ack').checked=false;revoke('download');};
	for(const id of ['new-password','new-password-confirm','verified']){$(id).oninput=()=>{$('ack').checked=false;revoke('download');};}
	$('inspect').onclick=async()=>{
		if(!opened||!begin()){return;}const revision=++outputEpoch, files=Array.from($('public').files);wipeRecipients();$('ack').checked=false;revoke('download');const candidates=[],seen=new Set(),lines=[];
		const current=()=>revision===outputEpoch;
		try{if(files.length>8){throw Error('too many keys');}for(const file of files){const data=await read(file,adapter.MAX_KEY,current,'public');try{if(!current()){data.fill(0);return;}const info=await adapter.inspectPublic(data);if(seen.has(info.fingerprint)){throw Error('duplicate key');}seen.add(info.fingerprint);lines.push(info.fingerprint+' '+info.userIDs.join(' / '));candidates.push({data,fingerprint:info.fingerprint});}catch(error){data.fill(0);throw error;}if(revision!==outputEpoch){return;}}if(revision===outputEpoch){recipients=candidates.splice(0);inspected=true;text('fingerprints',lines.join('\n'));text('output-status','公開鍵の有効性を検査しました。本人性は別経路で確認してください。');}}
		catch(_){if(revision===outputEpoch){text('output-status','公開鍵を検査できませんでした。');}}
		finally{for(const r of candidates){r.data.fill(0);}end();}
	};
	$('generate').onclick=async()=>{
		if(!begin()){return;}const session=epoch,name=$('key-name').value,pass=$('key-password').value,confirm=$('key-password-confirm').value;
		$('key-name').value=$('key-password').value=$('key-password-confirm').value='';revoke('key-download');text('key-status','生成中');
		try{if(pass!==confirm){throw Error('mismatch');}const key=await adapter.generate(name,pass);if(session!==epoch){return;}link('key-download',key.publicKey,'keycore-public.asc','application/pgp-keys');link('key-download',key.privateKey,'keycore-private-protected.asc','application/pgp-keys');link('key-download',key.revocationCertificate,'keycore-revocation.asc','application/pgp-keys');text('key-status','フィンガープリント: '+key.fingerprint);}
		catch(_){if(session===epoch){revoke('key-download');text('key-status','鍵を生成できませんでした。');}}
		finally{end();}
	};
	text('startup','オフライン暗号機能を有効にしました。');update();
}
// WebCryptoが利用できない環境では操作を有効にしない。
if(isSecureContext&&globalThis.crypto?.subtle&&typeof openpgp==='object'&&typeof RecoveryCrypto==='object'){bindRecoveryPage(RecoveryCrypto);}
