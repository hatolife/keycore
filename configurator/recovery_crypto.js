// 固定版OpenPGP.jsを使用する。現行のバイナリOpenPGP/MDC形式のみを受理する。
const RecoveryCrypto=(()=>{
	const MAX_CIPHER=3*1024*1024, MAX_KEY=1024*1024;
	const fail=()=>{throw Error('暗号化・復号または鍵の検証に失敗しました。');};
	const config=()=>({aeadProtect:false,v6Keys:false,preferredHashAlgorithm:openpgp.enums.hash.sha256,preferredSymmetricAlgorithm:openpgp.enums.symmetric.aes256,preferredCompressionAlgorithm:openpgp.enums.compression.uncompressed,s2kType:openpgp.enums.s2k.iterated,s2kIterationCountByte:255,maxArgon2MemoryExponent:16,maxDecompressedMessageSize:RecoveryBackup.MAX_BYTES,allowUnauthenticatedMessages:false,allowUnauthenticatedStream:false,ignoreMalformedPackets:false,ignoreUnsupportedPackets:false});
	// 外側パケット境界を検査する。暗号学的な完全性はOpenPGP.jsに委ねる。
	function envelope(data){
		if(!(data instanceof Uint8Array)||!data.length||data.length>MAX_CIPHER){fail();}
		let pos=0, publicKeys=0, passwords=0;
		const take=n=>{if(n>data.length-pos){fail();}const start=pos;pos+=n;return start;};
		const number=n=>{const start=take(n);let value=0;for(let i=start;i<pos;++i){value=value*256+data[i];}return value;};
		const length=()=>{const v=number(1);if(v<192){return [v,false];}if(v<224){return [(v-192)*256+number(1)+192,false];}if(v===255){return [number(4),false];}return [2**(v&31),true];};
		while(pos<data.length){
			const h=number(1);if(!(h&128)){fail();}let tag,size,partial;
			if(h&64){tag=h&63;[size,partial]=length();}else{tag=(h>>2)&15;const kind=h&3;if(kind===3){fail();}size=number(2**kind);partial=false;}
			if(![1,3,18].includes(tag)||!size||(partial&&(tag!==18||size<512))){fail();}
			const start=take(size);
			if(tag===1){if(++publicKeys>8){fail();}continue;}
			if(tag===3){if(++passwords>1){fail();}continue;}
			if(data[start]!==1){fail();}let chunks=0;
			while(partial){if(++chunks>8192){fail();}[size,partial]=length();take(size);}
			if(pos!==data.length||(!publicKeys&&!passwords)){fail();}return {publicKeys,passwords};
		}
		fail();
	}
	function password(value,creating=false){
		if(typeof value!=='string'||/[\u0000\r\n]/u.test(value)||Array.from(value).some(c=>{const n=c.codePointAt(0);return n>=0xd800&&n<=0xdfff;})){fail();}
		const raw=new TextEncoder().encode(value);try{if(!raw.length||raw.length>256||(creating&&Array.from(value).length<16)){fail();}}finally{raw.fill(0);}
		return value;
	}
	function keyInput(data){
		if(!(data instanceof Uint8Array)||!data.length||data.length>MAX_KEY){fail();}
		if(data[0]&128){return {binaryKeys:data};}
		const armor=new TextDecoder('utf-8',{fatal:true}).decode(data).trim();
		const m=/^-----BEGIN PGP (PUBLIC|PRIVATE) KEY BLOCK-----\r?\n[\s\S]+\r?\n-----END PGP \1 KEY BLOCK-----$/.exec(armor);
		if(!m||(armor.match(/-----BEGIN PGP /g)||[]).length!==1||(armor.match(/-----END PGP /g)||[]).length!==1){fail();}
		return {armoredKeys:armor};
	}
	async function readOne(data,privateKey){
		const keys=await openpgp.readKeys({...keyInput(data),config:config()});
		if(keys.length!==1||keys[0].isPrivate()!==privateKey||!/^[0-9a-f]{40}$/.test(keys[0].getFingerprint())){for(const key of keys){if(key.isPrivate()){key.clearPrivateParams();}}fail();}
		return keys[0];
	}
	// 公開鍵の本人性は利用者が別経路でフィンガープリントを照合する。
	async function inspectPublic(data){
		const key=await readOne(data,false);await key.getEncryptionKey(undefined,new Date(),undefined,{...openpgp.config,...config()});
		return {fingerprint:key.getFingerprint().toUpperCase(),userIDs:key.getUserIDs()};
	}
	async function encryptPayload(plain,recipients,passphrase,validate){
		validate(plain);
		if(!Array.isArray(recipients)||recipients.length>8||(!recipients.length&&passphrase===null)){fail();}
		const keys=[],seen=new Set();
		for(const r of recipients){const key=await readOne(r.data,false),fpr=key.getFingerprint().toUpperCase();if(fpr!==r.fingerprint||seen.has(fpr)){fail();}seen.add(fpr);keys.push(key);}
		const passwords=passphrase===null?[]:[password(passphrase,true)];
		const sessionKey=crypto.getRandomValues(new Uint8Array(32));
		try{
			const cipher=await openpgp.encrypt({message:await openpgp.createMessage({binary:plain}),encryptionKeys:keys,passwords,sessionKey:{data:sessionKey,algorithm:'aes256'},format:'binary',config:config()});
			const counts=envelope(cipher);if(counts.publicKeys!==keys.length||counts.passwords!==passwords.length){fail();}return cipher;
		}finally{sessionKey.fill(0);}
	}
	async function decryptPayload(cipher,method,passphrase,keyData,validate,progress=false){
		let key=null,unlocked=null,plain=null;
		try{
			const counts=envelope(cipher);if(progress&&(counts.publicKeys||counts.passwords!==1)){fail();}const opts={message:await openpgp.readMessage({binaryMessage:cipher,config:config()}),format:'binary',config:config()};
			if(method==='passphrase'&&counts.passwords){opts.passwords=[password(passphrase)];}
			else if(method==='key'&&counts.publicKeys){
				key=await readOne(keyData,true);unlocked=key;
				if(!key.isDecrypted()){unlocked=await openpgp.decryptKey({privateKey:key,passphrase:password(passphrase),config:config()});}
				opts.decryptionKeys=[unlocked];
			}else{fail();}
			const result=await openpgp.decrypt(opts);plain=result.data;
			// 初期版は署名の真正性を保証しない。署名付き入力は未対応とする。
			for(const signature of result.signatures){signature.verified.catch(()=>{});signature.signature.catch(()=>{});}
			if(result.signatures.length||!(plain instanceof Uint8Array)||plain.length>RecoveryBackup.MAX_BYTES){fail();}
			validate(plain);const out=plain;plain=null;return out;
		}finally{if(plain instanceof Uint8Array){plain.fill(0);}if(unlocked){unlocked.clearPrivateParams();}if(key&&key!==unlocked){key.clearPrivateParams();}}
	}

	// バックアップと進捗の形式検査を独立させる。任意平文の暗号化APIを公開しない。
	function encrypt(plain,recipients=[],passphrase=null){return encryptPayload(plain,recipients,passphrase,RecoveryBackup.decode);}
	function decrypt(cipher,method,passphrase,keyData=null){return decryptPayload(cipher,method,passphrase,keyData,RecoveryBackup.decode);}
	// バックアップ全体を検証し、明示選択した本体KCEまたは全履歴KCHだけを信頼済み転送処理へ借用させる。
	// isCurrentは接続個体・改訂・事前バックアップの確認を担当する。encryptEntryは個体に拘束した暗号化転送の実装であり、この関数はその暗号方式を定義しない。
	async function prepareHistoryRestoreTransfer({cipher,method,passphrase,keyData=null,entryId,revision,destination,whole=false,isCurrent,encryptEntry}){
		const uint32=n=>Number.isInteger(n)&&n>=0&&n<=0xffffffff;
		if(typeof whole!=='boolean'||(whole?(entryId!==undefined||destination!==0):(!uint32(entryId)||!entryId))||!uint32(revision)||!revision||!uint32(destination)||typeof isCurrent!=='function'||typeof encryptEntry!=='function'){fail();}
		const current=()=>{if(isCurrent(revision,destination)!==true){fail();}};
		let plain=null,selected=null,entry=null,transfer=null;
		try{
			current();plain=await decrypt(cipher,method,passphrase,keyData);current();
			const doc=RecoveryBackup.decode(plain);let section;
			if(whole){
				section=doc.sections.keyboard;
				if(section?.version!==2||!RecoveryBackup.deviceHistory(section,false).items.length){fail();}
			}else if(doc.sections.keyboard?.version===2){selected=RecoveryBackup.select(doc,['keyboard'],entryId);section=RecoveryBackup.decode(selected).sections.revision;}
			else if(doc.sections.revision?.version===2){section=doc.sections.revision;}
			else{fail();}
			if(!whole){
				const info=RecoveryBackup.deviceHistory(section,true);
				if(info.items.length!==1||info.items[0].id!==entryId){fail();}
			}
			entry=Uint8Array.from(atob(section.image),c=>c.charCodeAt(0));
			if(whole&&entry.length!==20192){fail();}
			plain.fill(0);if(selected){selected.fill(0);}current();
			transfer=await encryptEntry(entry,revision,destination);
			// 呼出し元が所有する入力を転送結果として返さず、失敗時にも消去しない。
			if(transfer instanceof Uint8Array&&(transfer.buffer===cipher.buffer||(keyData instanceof Uint8Array&&transfer.buffer===keyData.buffer))){transfer=null;fail();}
			current();
			// 転送形式の完全性は製品側復号器の責務。長さと借用元との重複のみをここで検査する。
			if(!(transfer instanceof Uint8Array)||!transfer.length||(whole?transfer.length!==20272:transfer.length>8192)||!(transfer[0]&128)||transfer.buffer===entry.buffer||transfer.buffer===plain.buffer||(selected&&transfer.buffer===selected.buffer)){fail();}
			const out=transfer;transfer=null;return out;
		}finally{for(const b of [plain,selected,entry,transfer]){if(b instanceof Uint8Array){b.fill(0);}}}
	}
	function encryptProgress(plain,passphrase){return encryptPayload(plain,[],passphrase,RecoveryRevocationProgress.decode);}
	function decryptProgress(cipher,passphrase){return decryptPayload(cipher,'passphrase',passphrase,null,RecoveryRevocationProgress.decode,true);}
	async function generate(name,passphrase){
		if(typeof name!=='string'||!name.trim()||Array.from(name).length>128||/[\u0000-\u001f\u007f<>]/u.test(name)){fail();}
		const generated=await openpgp.generateKey({type:'ecc',curve:'curve25519Legacy',userIDs:[{name}],passphrase:password(passphrase,true),format:'armored',config:config()});
		const data=new TextEncoder().encode(generated.publicKey),privateData=new TextEncoder().encode(generated.privateKey);let key=null;
		try{key=await readOne(privateData,true);if(key.isDecrypted()){fail();}const info=await inspectPublic(data);if(info.fingerprint!==key.getFingerprint().toUpperCase()){fail();}return {...generated,fingerprint:info.fingerprint};}
		finally{data.fill(0);privateData.fill(0);if(key){key.clearPrivateParams();}}
	}
	// 製品の転送・復元には使わない。完全性検証後も台帳だけから本人性は認定しない。
	const offline=Object.freeze({MAX_CIPHER,MAX_KEY,inspectPublic,encryptProgress,decryptProgress,generate,
		encrypt:(plain,recipients=[],passphrase=null)=>encryptPayload(plain,recipients,passphrase,RecoveryBackup.offline.decode),
		decrypt:(cipher,method,passphrase,keyData=null)=>decryptPayload(cipher,method,passphrase,keyData,RecoveryBackup.offline.decode)
	});
	return Object.freeze({MAX_CIPHER,MAX_KEY,envelope,inspectPublic,encrypt,decrypt,prepareHistoryRestoreTransfer,encryptProgress,decryptProgress,generate,offline});
})();
