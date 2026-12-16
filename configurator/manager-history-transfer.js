'use strict';
// 評価用の一回限りAES-GCM転送。鍵発行応答は信頼済みHTTPS層から受け取り、製品への登録は別途行う。
function createHistoryTransferEncryptor(grant,context,purpose,isCurrent,cryptoProvider=globalThis.crypto){
	const fail=()=>{throw Error('Invalid history transfer grant');};
	if(!(grant instanceof Uint8Array)){fail();}
	let header,active=true;
	const clear=()=>{active=false;grant.fill(0);};
	const uint32=n=>Number.isInteger(n)&&n>=0&&n<=0xffffffff;
	try{
		if(grant.length!==96||!context||typeof context.whole!=='boolean'||(context.whole&&context.destination!==0)||typeof context.device!=='bigint'||typeof context.channel!=='bigint'||!context.device||!context.channel||!uint32(context.generation)||!context.generation||!uint32(context.session)||!context.session||!uint32(context.revision)||!context.revision||!uint32(context.destination)||![1,2,3].includes(purpose)||(purpose===2&&!context.destination)||(purpose===3&&context.destination)||typeof isCurrent!=='function'||!cryptoProvider?.subtle){fail();}
		header=Uint8Array.from(grant.subarray(0,64));const v=new DataView(header.buffer);
		const lengths=context.whole||purpose===3?[20192]:[2032,3152];
		if(header[0]!==128||header[1]!==75||header[2]!==82||header[3]!==84||header[4]!==1||header[5]!==purpose||header[6]!==Number(context.whole)||header[7]||v.getBigUint64(8,true)!==context.device||v.getBigUint64(16,true)!==context.channel||v.getUint32(24,true)!==context.generation||v.getUint32(28,true)!==context.session||v.getUint32(32,true)!==context.revision||v.getUint32(36,true)!==context.destination||!lengths.includes(v.getUint32(40,true))||!v.getBigUint64(44,true)||!header.subarray(52).some(x=>x)||!grant.subarray(64).some(x=>x)||isCurrent()!==true){fail();}
	}catch(e){clear();throw e;}
	const length=new DataView(header.buffer).getUint32(40,true);let used=false;
	async function seal(entry){
		if(!active||used){fail();}used=true;let encrypted=null;
		try{
			if(!(entry instanceof Uint8Array)||entry.length!==length||entry.buffer===grant.buffer||isCurrent()!==true){fail();}
			const key=await cryptoProvider.subtle.importKey('raw',grant.subarray(64),'AES-GCM',false,['encrypt']);grant.fill(0);
			if(!active||isCurrent()!==true){fail();}
			encrypted=new Uint8Array(await cryptoProvider.subtle.encrypt({name:'AES-GCM',iv:header.subarray(52),additionalData:header,tagLength:128},key,entry));
			if(!active||isCurrent()!==true||encrypted.length!==length+16){fail();}
			const result=new Uint8Array(64+encrypted.length);result.set(header);result.set(encrypted,64);return result;
		}finally{if(encrypted)encrypted.fill(0);clear();}
	}
	return {seal,clear};
}
// isCurrent と requestGrant は認証済み接続の所有者が与える。応答の値で接続状態を更新しない。
// 復号・対象決定が済むまで鍵を要求せず、発行待ちの失効や画面終了も検査する。
function createHistoryTransferClient({context,isCurrent,requestGrant,cryptoProvider=globalThis.crypto}){
	if(!context||typeof isCurrent!=='function'||typeof requestGrant!=='function')throw Error('History transfer unavailable');
	const scope=Object.freeze({...context});
	let active=true,busy=false,encryptor=null;
	const current=()=>active&&isCurrent(scope)===true;
	function clear(){active=false;encryptor?.clear();}
	async function send(entry,revision,destination,purpose){
		if(busy||!(entry instanceof Uint8Array)||scope.revision!==revision||scope.destination!==destination||!current())throw Error('Stale history transfer');
		const n=entry.length;
		if(!(scope.whole||purpose===3?n===20192:n===2032||n===3152))throw Error('Invalid history image');
		busy=true;
		let grant=null,output=null;
		try{
			grant=await requestGrant(scope,purpose,n);
			if(!(grant instanceof Uint8Array)||grant.buffer===entry.buffer||!current())throw Error('Stale history grant');
			encryptor=createHistoryTransferEncryptor(grant,scope,purpose,current,cryptoProvider);
			output=await encryptor.seal(entry);
			if(!current())throw Error('Stale history transfer');
			const result=output;output=null;return result;
		}finally{
			if(grant instanceof Uint8Array&&grant.buffer!==entry.buffer)grant.fill(0);
			if(output)output.fill(0);
			encryptor?.clear();encryptor=null;busy=false;
		}
	}
	return Object.freeze({clear,
		encryptEntry:(b,r,d)=>send(b,r,d,1),
		encryptPrevious:(b,r,d)=>send(b,r,d,scope.destination?2:3)
	});
}
// post は同一個体・同一所有者を確認済みのHTTPS経路のみ。経路自身でCSRF/Originと配送結果を扱う。
// セッション・個体番号や鍵を要求本文に含めない。応答は呼出し側の単回暗号器が検証・消去する。
function historyTransferGrantRequest(post){
	if(typeof post!=='function')throw Error('History transfer unavailable');
	return async(scope,purpose,n)=>{
		const u32=x=>Number.isInteger(x)&&x>=0&&x<=0xffffffff;
		if(!scope||typeof scope.whole!=='boolean'||!u32(scope.revision)||!scope.revision||!u32(scope.destination)||
			(scope.whole&&scope.destination)||![1,2,3].includes(purpose)||(purpose===2&&!scope.destination)||
			(purpose===3&&scope.destination)||!(scope.whole||purpose===3?n===20192:n===2032||n===3152)){
			throw Error('Invalid history grant request');
		}
		const b=new Uint8Array(16),v=new DataView(b.buffer);b[0]=purpose;b[1]=Number(scope.whole);
		v.setUint32(4,scope.revision,true);v.setUint32(8,scope.destination,true);v.setUint32(12,n,true);
		try{return await post('/api/v1/history-restore-grant',b);}finally{b.fill(0);}
	};
}
if(typeof module!=='undefined'&&module.exports){module.exports={createHistoryTransferEncryptor,createHistoryTransferClient,historyTransferGrantRequest};}
