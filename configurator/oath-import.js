// Base32およびotpauth URIをローカルで解析する。エラーに入力内容を含めない。
const KeyCoreOathImport=(()=>{
	const fail=()=>{ throw new Error('未対応または不正なOATH登録情報です。'); };
	function decodeBase32(text){
		if(typeof text!=='string' || text.length>208 || !/^[A-Za-z2-7]+={0,6}$/.test(text)){ fail(); }
		const raw=text.replace(/=+$/,'').toUpperCase(), padding=text.length-raw.length;
		const required=({0:0,2:6,4:4,5:3,7:1})[raw.length%8];
		if(required===undefined || (padding && padding!==required)){ fail(); }
		const size=Math.floor(raw.length*5/8);
		if(size<16 || size>128){ fail(); }
		const out=new Uint8Array(size); let bits=0, acc=0, pos=0;
		for(const ch of raw){ acc=(acc<<5)|'ABCDEFGHIJKLMNOPQRSTUVWXYZ234567'.indexOf(ch); bits+=5; if(bits>=8){ bits-=8; out[pos++]=acc>>bits; acc&=(1<<bits)-1; } }
		if(acc!==0){ out.fill(0); fail(); }
		return out;
	}
	function decodeText(s){
		let value; try{ value=decodeURIComponent(s); }catch{ fail(); }
		if(!value || value.length>256 || /[\u0000-\u001f\u007f]/.test(value)){ fail(); }
		return value;
	}
	function parseUri(text){
		if(typeof text!=='string' || text.length>4096 || /[\s#]/.test(text)){ fail(); }
		const match=/^otpauth:\/\/(totp|hotp)\/([^/?]+)\?(.+)$/.exec(text);
		if(!match){ fail(); }
		const type=match[1], label=decodeText(match[2]), params=new Map();
		for(const field of match[3].split('&')){
			const i=field.indexOf('='); if(i<=0){ fail(); }
			const key=field.slice(0,i); if(!['secret','issuer','algorithm','digits','period','counter'].includes(key) || params.has(key)){ fail(); }
			params.set(key,decodeText(field.slice(i+1)));
		}
		const algorithm=params.get('algorithm')||'SHA1', digits=params.get('digits')||'6', period=params.get('period')||'30';
		if(!['SHA1','SHA256','SHA512'].includes(algorithm) || !['6','8'].includes(digits)){ fail(); }
		let counter=null;
		if(type==='hotp'){
			const value=params.get('counter'); if(params.has('period') || !value || !/^(0|[1-9][0-9]{0,19})$/.test(value)){ fail(); }
			counter=BigInt(value); if(counter>=18446744073709551615n){ fail(); }
		}else if(params.has('counter') || !/^[1-9][0-9]{0,2}$/.test(period) || Number(period)<15 || Number(period)>120){ fail(); }
		const colon=label.indexOf(':'), prefix=colon<0?'':label.slice(0,colon).trim(), account=(colon<0?label:label.slice(colon+1)).trim(), issuer=params.get('issuer')||prefix;
		if(!account || (colon>=0 && !prefix) || (prefix && params.has('issuer') && prefix!==issuer)){ fail(); }
		const secret=decodeBase32(params.get('secret'));
		return {type,account,issuer,algorithm,digits:Number(digits),period:type==='totp'?Number(period):null,counter,secret};
	}
	// v1の既定条件およびv2の追加制限を正規化する。
	function validatePolicy(policy){
		if(policy===undefined)return Object.freeze({enabled:15,fresh:0,physical:0});
		if(!policy||!['enabled','fresh','physical'].every(k=>Number.isInteger(policy[k])&&policy[k]>=0&&policy[k]<=15)||(policy.fresh&~policy.enabled)||(policy.physical&~policy.enabled))fail();
		return Object.freeze({enabled:policy.enabled,fresh:policy.fresh,physical:policy.physical});
	}
	// KCOA v1/v2の登録候補を生成する。通信・保存・IDの割当は行わない。
	function encodeRegistration(record){
		if(!record || !['totp','hotp'].includes(record.type) || !['SHA1','SHA256','SHA512'].includes(record.algorithm) || ![6,8].includes(record.digits) || !(record.secret instanceof Uint8Array) || record.secret.length<16 || record.secret.length>128){ fail(); }
		const totp=record.type==='totp';
		if(totp?(!Number.isInteger(record.period)||record.period<15||record.period>120||record.counter!==null):(record.period!==null||typeof record.counter!=='bigint'||record.counter<0n||record.counter>=18446744073709551615n)){ fail(); }
		const encoder=new TextEncoder(),decoder=new TextDecoder('utf-8',{fatal:true,ignoreBOM:true});
		function text(value,required){
			if(typeof value!=='string'||value.length>256||(required&&!value)||/[\u0000-\u001f\u007f-\u009f]/u.test(value)){ fail(); }
			const bytes=encoder.encode(value); if(bytes.length>256||decoder.decode(bytes)!==value){ fail(); } return bytes;
		}
		const issuer=text(record.issuer,false),account=text(record.account,true),out=new Uint8Array(672),view=new DataView(out.buffer);
		const policy=validatePolicy(record.policy),extended=policy.enabled!==15||policy.fresh!==0||policy.physical!==0;
		out.set([75,67,79,65,extended?2:1,totp?0:1,['SHA1','SHA256','SHA512'].indexOf(record.algorithm),record.digits]);
		view.setUint16(8,totp?record.period:0,true);view.setUint16(10,record.secret.length,true);view.setUint16(12,issuer.length,true);view.setUint16(14,account.length,true);view.setBigUint64(16,totp?0n:record.counter,true);
		if(extended)out.set([policy.enabled,policy.fresh,policy.physical],24);
		out.set(issuer,32);out.set(account,288);out.set(record.secret,544);return out;
	}
	// 呼出し元は登録・取消時に返却バイト列を消去する。JS文字列の物理消去は保証できない。
	return Object.freeze({decodeBase32,parseUri,encodeRegistration,validatePolicy});
})();
if(typeof module!=='undefined' && module.exports){ module.exports=KeyCoreOathImport; }
