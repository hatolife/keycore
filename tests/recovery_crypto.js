const assert=require('node:assert/strict'),fs=require('node:fs'),path=require('node:path'),os=require('node:os'),vm=require('node:vm'),crypto=require('node:crypto');
const {spawnSync}=require('node:child_process');
const args=process.argv.slice(2);
if(args.length>1||(args.length&&args[0]!=='--restore-only')){console.error('Usage: node tests/recovery_crypto.js [--restore-only]');process.exit(2);}
const restoreOnly=args.length===1;
const root=path.resolve(__dirname,'..'),library=fs.readFileSync(process.env.KEYCORE_OPENPGP_JS);
assert.equal(crypto.createHash('sha256').update(library).digest('hex'),'5c2c44a97f16aee9ff1b7bfdc483b63a3139ad830d81ec5f61c1c0c0e5618ba5');
const adapter=vm.runInThisContext([library.toString('utf8'),...['kckm.js','kcix.js','backup_document.js','recovery_revocation.js','recovery_crypto.js'].map(p=>fs.readFileSync(path.join(root,'configurator',p),'utf8'))].join('\n')+'\n;RecoveryCrypto;');
const encoder=new TextEncoder(),password='試験専用の十分に長いパスフレーズ',keyPassword='試験専用の別の長い鍵パスフレーズ';
const temp=fs.mkdtempSync(path.join(os.tmpdir(),'keycore-browser-crypto-'));
const home=name=>{const dir=path.join(temp,name);fs.mkdirSync(dir,{mode:0o700});return dir;};
const homes=restoreOnly?[]:[home('browser-key'),home('gpg-key'),home('password-only')];
function gpg(dir,options,data){
	const r=spawnSync('gpg',['--no-options','--homedir',dir,'--batch','--no-tty','--pinentry-mode','loopback','--no-symkey-cache','--disable-dirmngr','--no-auto-key-retrieve',...options],{input:data,timeout:30000,maxBuffer:4*1024*1024});
	assert.equal(r.status,0,'GnuPG fixture operation failed');return r.stdout;
}
const fingerprint=dir=>gpg(dir,['--with-colons','--list-keys']).toString().split('\n').find(line=>line.startsWith('fpr:')).split(':')[9];
function gpgDecrypt(dir,cipher,pwd){
	const file=path.join(temp,'encrypted.pgp');fs.writeFileSync(file,cipher);return gpg(dir,['--passphrase-fd','0','--output','-','--decrypt',file],Buffer.from(pwd+'\n'));
}
// 実OpenPGP復号・ファイル選択・復元クライアントを接続し、個体拘束Portだけを模擬する。
async function testRestoreFile(cipher,one,method,passphrase,keyData=null){
	const {mountHistoryRestoreFromBackup,createHistoryRestoreClient}=require('../configurator/manager-history-restore.js');
	const rows=[{id:1,flags:3,name:'current'}],calls=[],buffers=[];let closed=0,borrowed=null;
	function node(tag){return {tag,ownerDocument:doc,textContent:'',value:'',files:[],children:[],checked:false,disabled:false,append(...items){this.children.push(...items);},replaceChildren(...items){this.children=items;},setAttribute(k,v){this[k]=v;}};}
	const doc={createElement:node},uiRoot=node('main');
	const request=async(op,body)=>{
		calls.push(op);buffers.push(body);
		if(op==='cancel')return new Uint8Array(0);
		assert.equal(op,'prepare');const v=new DataView(body.buffer,body.byteOffset,body.byteLength);assert.equal(v.getUint32(0,true),22);assert.equal(v.getUint32(4,true),0);assert.deepEqual([...body.subarray(8)],[0xc3,1,42]);
		const out=new Uint8Array(152),w=new DataView(out.buffer);out.set([75,67,82,80,1,1,2,0]);w.setBigUint64(8,19n,true);w.setUint32(16,22,true);w.setUint32(20,3000,true);w.setUint32(24,4000,true);out.set([3,3,3,3],28);
		for(const [i,id,flags,name] of [[0,1,3,'current'],[1,1,3,'current'],[2,23,0,'restore']]){const off=32+40*i,b=encoder.encode(name);w.setUint32(off,id,true);out[off+4]=flags;out[off+5]=b.length;out.set(b,off+8);}return out;
	};
	const client=createHistoryRestoreClient(request,async()=>false);
	const cryptoAdapter={MAX_CIPHER:adapter.MAX_CIPHER,MAX_KEY:adapter.MAX_KEY,async prepareHistoryRestoreTransfer(opts){buffers.push(opts.cipher);if(opts.keyData)buffers.push(opts.keyData);return adapter.prepareHistoryRestoreTransfer(opts);}};
	const ui=mountHistoryRestoreFromBackup(uiRoot,client,22,rows,{cryptoAdapter,isCurrent:(r,d)=>r===22&&d===0,encryptEntry:async(entry,r,d)=>{assert.deepEqual(entry,one);assert.equal(r,22);assert.equal(d,0);borrowed=entry;return Uint8Array.of(0xc3,1,42);}},()=>++closed);
	const [fields,panel]=uiRoot.children;const [file,mode,key,password,source]=fields.children.slice(1,6).map(x=>x.children[0]);const destination=panel.children[2].children[0];
	mode.value=method;mode.onchange();file.files=[new Blob([cipher])];file.onchange();if(keyData){key.files=[new Blob([keyData])];key.onchange();}password.value=passphrase;password.oninput();source.value='20';source.oninput();destination.value='0';destination.onchange();
	assert(!panel.children[3].disabled);await panel.children[3].onclick();assert.equal(client.state(),'reserved');assert.deepEqual(calls,['prepare']);assert.equal(password.value,'');assert(borrowed.every(x=>!x));assert(buffers.every(b=>b.every(x=>!x)));
	await panel.children[9].onclick();panel.children.at(-1).onclick();assert.equal(closed,1);assert.equal(uiRoot.children.length,0);ui.clear();
}
async function testHistoryRestore(recipient,privateData){
	// 実OpenPGP暗号文の全分類を検査し、明示選択したKCEだけを転送Portに渡す。
	const historyFixture=spawnSync('python3',['-c',"from test_history_backup_document import fixture,compact_fixture; from selective_backup import export_device_history; import json,base64; _,whole,single=fixture(); cases=[(whole,single),compact_fixture(True)]; print(json.dumps([[base64.b64encode(export_device_history(kind,raw,dict(version=1,items=[]))).decode(),base64.b64encode(one).decode()] for full,one in cases for kind,raw in [('keyboard',full),('revision',one)]]))"],{env:{...process.env,PYTHONPATH:[path.join(root,'tools'),path.join(root,'tests')].join(path.delimiter)}});
	assert.equal(historyFixture.status,0,'Device history fixture failed');
	for(const [encoded,expected] of JSON.parse(historyFixture.stdout)){
		const source=Uint8Array.from(Buffer.from(encoded,'base64')),one=Uint8Array.from(Buffer.from(expected,'base64'));
		const cipher=await adapter.encrypt(source,[recipient],null);let borrowed=null,calls=0,valid=true,output=null;
		const opts={cipher,method:'key',passphrase:keyPassword,keyData:privateData,entryId:20,revision:22,destination:0,isCurrent:(r,d)=>valid&&r===22&&d===0,encryptEntry:async(entry,r,d)=>{assert.equal(r,22);assert.equal(d,0);assert.deepEqual(entry,one);borrowed=entry;calls++;output=Uint8Array.of(0xc3,1,42);return output;}};
		assert.deepEqual(await adapter.prepareHistoryRestoreTransfer(opts),Uint8Array.of(0xc3,1,42));assert(borrowed.every(b=>!b));assert.equal(calls,1);
		await assert.rejects(adapter.prepareHistoryRestoreTransfer({...opts,entryId:99}));assert.equal(calls,1);
		const corrupt=cipher.slice();corrupt[corrupt.length-12]^=1;await assert.rejects(adapter.prepareHistoryRestoreTransfer({...opts,cipher:corrupt}));assert.equal(calls,1);
		await assert.rejects(adapter.prepareHistoryRestoreTransfer({...opts,encryptEntry:async entry=>{borrowed=entry;throw Error('Transfer failed');}}));assert(borrowed.every(b=>!b));
		await assert.rejects(adapter.prepareHistoryRestoreTransfer({...opts,encryptEntry:async entry=>{borrowed=entry;return entry;}}));assert(borrowed.every(b=>!b));
		// 転送出力が呼出し元の暗号文や秘密鍵のビューと重ならないことを確認する。
		const originalCipher=cipher.slice(),originalKey=privateData.slice();
		for(const alias of [cipher.subarray(0,3),privateData.subarray(0,3)]){
			await assert.rejects(adapter.prepareHistoryRestoreTransfer({...opts,encryptEntry:async entry=>{borrowed=entry;return alias;}}));
			assert(borrowed.every(b=>!b));assert.deepEqual(cipher,originalCipher);assert.deepEqual(privateData,originalKey);
		}
		await assert.rejects(adapter.prepareHistoryRestoreTransfer({...opts,encryptEntry:async entry=>{borrowed=entry;valid=false;return privateData.subarray(0,3);}}));
		assert(borrowed.every(b=>!b));assert.deepEqual(privateData,originalKey);valid=true;
		originalCipher.fill(0);originalKey.fill(0);
		await assert.rejects(adapter.prepareHistoryRestoreTransfer({...opts,encryptEntry:async entry=>{borrowed=entry;output=Uint8Array.of(0xc3,1,42);valid=false;return output;}}));assert(borrowed.every(b=>!b));assert(output.every(b=>!b));
		await assert.rejects(adapter.prepareHistoryRestoreTransfer(opts));assert.equal(calls,1);
		assert.deepEqual(await adapter.decrypt(cipher,'key',keyPassword,privateData),source);
		await testRestoreFile(cipher,one,'key',keyPassword,privateData);
		await testRestoreFile(await adapter.encrypt(source,[],password),one,'passphrase',password);
	}
}
async function main(){
	const generated=await adapter.generate('KeyCore browser test',keyPassword);
	const publicData=encoder.encode(generated.publicKey),privateData=encoder.encode(generated.privateKey),info=await adapter.inspectPublic(publicData);
	assert.equal(info.fingerprint,generated.fingerprint);
	const recipient={data:publicData,fingerprint:info.fingerprint};
	if(restoreOnly){
		try{await testHistoryRestore(recipient,privateData);}
		finally{privateData.fill(0);}
		console.log('Recovery OpenPGP.js history restore PASS (no GnuPG interoperability)');
		return;
	}
	// 既存Python版から実文書を生成して、暗号化の前後でバイト一致を検査する。
	const fixture=spawnSync('python3',['-c',"from selective_backup import export; from test_keymap_history import History,image,DATE; from test_credential_inventory import record; import sys; sys.stdout.buffer.write(export(['keyboard','inventory'], History(image(4),'試験',saved_at=DATE),dict(version=1,items=[record()])))"],{env:{...process.env,PYTHONPATH:[path.join(root,'tools'),path.join(root,'tests')].join(path.delimiter)}});
	assert.equal(fixture.status,0,'Python fixture failed');const plain=Uint8Array.from(fixture.stdout);
	gpg(homes[0],['--import'],privateData);assert.equal(fingerprint(homes[0]),info.fingerprint);
	for(const [recipients,pwd] of [[[recipient],null],[[],password],[[recipient],password]]){
		const cipher=await adapter.encrypt(plain,recipients,pwd);assert.deepEqual(adapter.envelope(cipher),{publicKeys:recipients.length,passwords:pwd===null?0:1});
		if(recipients.length){assert.deepEqual(await adapter.decrypt(cipher,'key',keyPassword,privateData),plain);assert.deepEqual(Uint8Array.from(gpgDecrypt(homes[0],cipher,keyPassword)),plain);}
		if(pwd!==null){assert.deepEqual(await adapter.decrypt(cipher,'passphrase',pwd),plain);assert.deepEqual(Uint8Array.from(gpgDecrypt(homes[2],cipher,pwd)),plain);await assert.rejects(adapter.decrypt(cipher,'passphrase','wrong'));}
		const corrupt=cipher.slice();corrupt[corrupt.length-12]^=1;
		const method=recipients.length?'key':'passphrase',pass=recipients.length?keyPassword:password;
		for(const invalid of [corrupt,cipher.subarray(0,-1),Uint8Array.from([...cipher,0]),Uint8Array.from([...cipher,...cipher])]){await assert.rejects(adapter.decrypt(invalid,method,pass,privateData));}
	}
	await testHistoryRestore(recipient,privateData);
	// 独立したGnuPG鍵・暗号文をブラウザ向け配布物で復号する。
	gpg(homes[1],['--passphrase','test-only-gpg-key-passphrase','--quick-generate-key','KeyCore GnuPG test <gpg@example.invalid>','rsa2048','encr','1d']);
	const fpr=fingerprint(homes[1]),gpgPublic=gpg(homes[1],['--export',fpr]),gpgPrivate=gpg(homes[1],['--passphrase','test-only-gpg-key-passphrase','--export-secret-keys',fpr]);
	assert.equal((await adapter.inspectPublic(Uint8Array.from(gpgPublic))).fingerprint,fpr);
	for(const [publicKey,symmetric] of [[true,false],[false,true],[true,true]]){
		const options=['--rfc4880','--compress-algo','none','--cipher-algo','AES256','--s2k-cipher-algo','AES256','--s2k-mode','3','--s2k-digest-algo','SHA256','--s2k-count','65011712','--trust-model','always'];
		if(publicKey){options.push('--recipient',fpr,'--encrypt');}if(symmetric){options.push('--passphrase',password,'--symmetric');}
		const cipher=Uint8Array.from(gpg(homes[1],options,plain));
		if(publicKey){assert.deepEqual(await adapter.decrypt(cipher,'key','test-only-gpg-key-passphrase',Uint8Array.from(gpgPrivate)),plain);await assert.rejects(adapter.decrypt(cipher,'key','wrong',privateData));}
		if(symmetric){assert.deepEqual(await adapter.decrypt(cipher,'passphrase',password),plain);}
	}
	await assert.rejects(adapter.inspectPublic(privateData));await assert.rejects(adapter.encrypt(plain,[{...recipient,fingerprint:'A'.repeat(40)}],null));await assert.rejects(adapter.encrypt(plain,[recipient,recipient],null));
	await assert.rejects(adapter.generate('weak','short'));await assert.rejects(adapter.encrypt(plain,[],'short'));await assert.rejects(adapter.encrypt(encoder.encode('{}'),[],password));
	const malformed=Uint8Array.from(gpg(homes[2],['--passphrase',password,'--rfc4880','--cipher-algo','AES256','--symmetric'],Buffer.from('{}')));await assert.rejects(adapter.decrypt(malformed,'passphrase',password));
	// 失効進捗は既存バックアップと別形式で、元台帳全体に拘束される。
	const inventory=RecoveryBackup.decode(plain).sections.inventory, id=inventory.items[0].id;
	const progress=await RecoveryRevocationProgress.encode(inventory,new Map([[id,'checking']]));
	try{
		const cipher=await adapter.encryptProgress(progress,password);
		assert.deepEqual(adapter.envelope(cipher),{publicKeys:0,passwords:1});
		const decoded=await adapter.decryptProgress(cipher,password);
		try{assert.deepEqual(decoded,progress);assert.deepEqual(await RecoveryRevocationProgress.restore(inventory,decoded),new Map([[id,'checking']]));}finally{decoded.fill(0);}
		assert.deepEqual(Uint8Array.from(gpgDecrypt(homes[2],cipher,password)),progress);
		const independent=Uint8Array.from(gpg(homes[2],['--rfc4880','--compress-algo','none','--cipher-algo','AES256','--passphrase',password,'--symmetric'],progress));
		assert.deepEqual(await adapter.decryptProgress(independent,password),progress);
		const corrupt=cipher.slice();corrupt[corrupt.length-12]^=1;
		await assert.rejects(adapter.decryptProgress(corrupt,password));await assert.rejects(adapter.decryptProgress(cipher,'wrong'));
		await assert.rejects(adapter.decrypt(cipher,'passphrase',password));await assert.rejects(adapter.encrypt(progress,[],password));
		await assert.rejects(adapter.encryptProgress(plain,password));await assert.rejects(adapter.decryptProgress(await adapter.encrypt(plain,[],password),password));
		await assert.rejects(adapter.encryptProgress(progress.subarray(0,-1),password));
	}finally{progress.fill(0);}
	console.log('Recovery OpenPGP.js / GnuPG interoperability PASS');
}
main().catch(error=>{console.error(error.message);process.exitCode=1;}).finally(()=>{for(const dir of homes){spawnSync('gpgconf',['--homedir',dir,'--kill','all']);}fs.rmSync(temp,{recursive:true,force:true});});
