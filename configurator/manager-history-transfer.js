'use strict';
// 評価用の一回限りAES-GCM転送。鍵発行応答は信頼済みHTTPS層から受け取り、製品への登録は別途行う。
function createHistoryTransferEncryptor(grant,context,purpose,isCurrent,cryptoProvider=globalThis.crypto){
	const fail=()=>{throw Error('Invalid history transfer grant');};
	if(!(grant instanceof Uint8Array)){fail();}
	let header,active=true;
	const clear=()=>{active=false;grant.fill(0);};
	const uint32=n=>Number.isInteger(n)&&n>=0&&n<=0xffffffff;
	try{
		if(grant.length!==96||!context||context.whole!==false||typeof context.device!=='bigint'||typeof context.channel!=='bigint'||!context.device||!context.channel||!uint32(context.generation)||!context.generation||!uint32(context.session)||!context.session||!uint32(context.revision)||!context.revision||!uint32(context.destination)||![1,2].includes(purpose)||(purpose===2&&!context.destination)||typeof isCurrent!=='function'||!cryptoProvider?.subtle){fail();}
		header=grant.slice(0,64);const v=new DataView(header.buffer);
		if(header[0]!==128||header[1]!==75||header[2]!==82||header[3]!==84||header[4]!==1||header[5]!==purpose||header[6]||header[7]||v.getBigUint64(8,true)!==context.device||v.getBigUint64(16,true)!==context.channel||v.getUint32(24,true)!==context.generation||v.getUint32(28,true)!==context.session||v.getUint32(32,true)!==context.revision||v.getUint32(36,true)!==context.destination||![2032,3152].includes(v.getUint32(40,true))||!v.getBigUint64(44,true)||!header.subarray(52).some(x=>x)||!grant.subarray(64).some(x=>x)||isCurrent()!==true){fail();}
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
if(typeof module!=='undefined'&&module.exports){module.exports={createHistoryTransferEncryptor};}
