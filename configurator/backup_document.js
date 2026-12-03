// 暗号学的検証を終えた平文だけを受け取る。通信・永続化・暗号処理は行わない。
const RecoveryBackup=(()=>{
	const MAX_BYTES=2*1024*1024, MAX_HISTORY=256*1024, MAX_INVENTORY=1024*1024, MAX_IMAGE=16+4*8192;
	const KINDS=['keyboard','revision','inventory'];
	const PASSKEYS=['fido2-discoverable','fido2-nondiscoverable','u2f'];
	const TYPES=[...PASSKEYS,'fido-pin','manager-pin','totp','hotp'];
	const SOURCES=['device','user','backup','host'];
	const TIMES=['created_at','registered_at','first_seen_at','last_verified_at','replaced_at','deleted_at','last_used_at'];
	const STATES=['pending','registered','old-registration-removed','deferred','not-required'];
	const accepted=new WeakSet();
	const fail=()=>{throw Error('バックアップの形式・内容が不正です。');};
	const bytes=value=>new TextEncoder().encode(JSON.stringify(value));
	const object=value=>value!==null&&typeof value==='object'&&!Array.isArray(value);
	const integer=(value,min,max)=>Number.isInteger(value)&&value>=min&&value<=max;
	const fields=(value,names)=>{if(!object(value)||Object.keys(value).length!==names.length||!names.every(k=>Object.hasOwn(value,k))){fail();}};
	// JSON.parseだけでは重複キーが上書きされるため、キーの復号後に重複を検査する。
	function strictJson(text){
		let p=0, count=0; const num=/-?(?:0|[1-9][0-9]*)/y;
		const whitespace=()=>{while(p<text.length&&' \t\r\n'.includes(text[p])){++p;}};
		const string=()=>{
			const start=p++;
			while(p<text.length){const c=text[p++];if(c==='\\'){++p;}else if(c==='"'){try{return JSON.parse(text.slice(start,p));}catch(_){fail();}}}
			fail();
		};
		function value(depth){
			if(depth>32||++count>100000){fail();}whitespace();const c=text[p];
			if(c==='"'){return string();}
			if(c==='{'||c==='['){
				++p;const obj=c==='{', end=obj?'}':']', result=obj?Object.create(null):[];
				whitespace();if(text[p]===end){++p;return result;}
				while(true){
					if(obj){whitespace();if(text[p]!=='"'){fail();}const key=string();whitespace();if(Object.hasOwn(result,key)||text[p++]!==':'){fail();}result[key]=value(depth+1);}
					else{result.push(value(depth+1));}
					whitespace();const separator=text[p++];if(separator===end){return result;}if(separator!==','){fail();}
				}
			}
			for(const [word,result] of [['true',true],['false',false],['null',null]]){if(text.startsWith(word,p)){p+=word.length;return result;}}
			num.lastIndex=p;const match=num.exec(text);
			// 現行形式の数値フィールドは整数のみ。丸めによるID衝突を拒否する。
			if(!match||match[0].length>17){fail();}const n=Number(match[0]);
			if(!integer(n,-(2**53),2**53)||BigInt(match[0])!==BigInt(n)){fail();}p=num.lastIndex;return n;
		}
		const result=value(0);whitespace();if(p!==text.length){fail();}return result;
	}
	function label(value,limit,required=false){
		if(typeof value!=='string'||(required&&/^[\u0009-\u000d\u001c-\u0020\u0085\u00a0\u1680\u2000-\u200a\u2028\u2029\u202f\u205f\u3000]*$/u.test(value))){fail();}
		let count=0;for(const c of value){const n=c.codePointAt(0);if(++count>limit||n<32||(n>=0xd800&&n<=0xdfff)){fail();}}
	}
	function validDate(value,second,history=false){
		if(typeof value!=='string'||!(second?/^[0-9]{4}-[0-9]{2}-[0-9]{2}T[0-9]{2}:[0-9]{2}:[0-9]{2}Z$/:/^[0-9]{4}-[0-9]{2}-[0-9]{2}$/).test(value)){fail();}
		// $は末尾改行の前にも一致するため、長さも固定する。
		if(value.length!==(second?20:10)){fail();}
		const y=Number(value.slice(0,4)),m=Number(value.slice(5,7)),d=Number(value.slice(8,10));
		const days=[31,y%4===0&&(y%100!==0||y%400===0)?29:28,31,30,31,30,31,31,30,31,30,31];
		if(y<(history?1000:1)||m<1||m>12||d<1||d>days[m-1]||(second&&(Number(value.slice(11,13))>23||Number(value.slice(14,16))>59||Number(value.slice(17,19))>59))){fail();}
	}
	function validateTime(t){
		if(t===null){return;}fields(t,['value','precision','source','confidence']);
		if(!SOURCES.includes(t.source)||!['verified','reported','estimated'].includes(t.confidence)||!['day','second'].includes(t.precision)){fail();}validDate(t.value,t.precision==='second');
	}
	function inventory(doc){
		fields(doc,doc?.version===3?['version','items','replacements']:['version','items']);
		if(![1,2,3].includes(doc.version)||!Array.isArray(doc.items)||doc.items.length>1024||bytes(doc).length>MAX_INVENTORY){fail();}
		const names=['id','kind','device','service','rp_id','account','comment','source','presence','pin_configured','recovery','times'];
		if(doc.version>=2){names.push('display_label');}const items=new Map();
		for(const i of doc.items){
			fields(i,names);
			if(typeof i.id!=='string'||i.id.length!==32||!/^[0-9a-f]{32}$/.test(i.id)||items.has(i.id)||!TYPES.includes(i.kind)||!SOURCES.includes(i.source)||!['present','removed','unknown'].includes(i.presence)||!STATES.includes(i.recovery)){fail();}
			items.set(i.id,i);
			for(const [k,limit] of [['device',128],['service',256],['rp_id',253],['account',256],['comment',512]]){label(i[k],limit,k==='device');}
			if(doc.version>=2){label(i.display_label,128);if(!PASSKEYS.includes(i.kind)&&i.display_label){fail();}}
			if(['fido-pin','manager-pin'].includes(i.kind)){if(i.rp_id||i.account||(i.pin_configured!==null&&typeof i.pin_configured!=='boolean')){fail();}}else if(i.pin_configured!==null){fail();}
			fields(i.times,TIMES);for(const t of Object.values(i.times)){validateTime(t);}
		}
		if(doc.version!==3){return;}
		const links=doc.replacements;if(!object(links)||Object.keys(links).length>items.size){fail();}const seen=new Set();
		for(const [old,next] of Object.entries(links)){
			if(typeof next!=='string'||old===next||!items.has(old)||!items.has(next)||seen.has(next)){fail();}seen.add(next);
			const a=items.get(old),b=items.get(next);if(!PASSKEYS.includes(a.kind)||!PASSKEYS.includes(b.kind)||a.rp_id!==b.rp_id||a.account!==b.account){fail();}label(a.rp_id,253,true);label(a.account,256,true);
		}
		for(let old of Object.keys(links)){const visited=new Set();while(Object.hasOwn(links,old)){if(visited.has(old)){fail();}visited.add(old);old=links[old];}}
	}
	function image(value){
		if(typeof value!=='string'||value.length>4*Math.ceil(MAX_IMAGE/3)||!value.length||!/^(?:[A-Za-z0-9+/]{4})*(?:[A-Za-z0-9+/]{2}==|[A-Za-z0-9+/]{3}=)?$/.test(value)||value.length%4){fail();}
		let raw;try{raw=atob(value);}catch(_){fail();}if(btoa(raw)!==value||raw.length<20||raw.length>MAX_IMAGE){fail();}
		const data=Uint8Array.from(raw,c=>c.charCodeAt(0));let map;try{map=decode(data);}catch(_){fail();}
		if(!map.board||map.keys*map.layers>8192){fail();}return map;
	}
	function history(doc,single){
		fields(doc,['version','active','next_id','items']);
		if(doc.version!==1||!Array.isArray(doc.items)||doc.items.length<1||doc.items.length>5||(single&&doc.items.length!==1)||bytes(doc).length>MAX_HISTORY){fail();}
		let last=0, geometry=null;const ids=new Set(), images=new Set();
		for(const i of doc.items){
			fields(i,['id','name','comment','saved_at','protected','image']);
			if(!integer(i.id,1,Number.MAX_SAFE_INTEGER)||i.id<=last||typeof i.protected!=='boolean'||images.has(i.image)){fail();}
			last=i.id;ids.add(i.id);images.add(i.image);label(i.name,80,true);label(i.comment,512);validDate(i.saved_at,true,true);
			const m=image(i.image),g=[m.board,m.keys,m.layers].join(':');if(geometry!==null&&g!==geometry){fail();}geometry=g;
		}
		if(!ids.has(doc.active)||!integer(doc.next_id,last+1,2**53)){fail();}
	}
	function freeze(value){if(value!==null&&typeof value==='object'){for(const v of Object.values(value)){freeze(v);}Object.freeze(value);}return value;}
	// 本体Secure台帳の読み取りにも同じ厳格な形式検査を使用する。
	function decodeInventory(data){
		if(!(data instanceof Uint8Array)||!data.length||data.length>MAX_INVENTORY){fail();}
		let text;try{text=new TextDecoder('utf-8',{fatal:true,ignoreBOM:true}).decode(data);}catch(_){fail();}
		const doc=strictJson(text);inventory(doc);return freeze(doc);
	}
	function decodeDocument(data){
		if(!(data instanceof Uint8Array)||!data.length||data.length>MAX_BYTES){fail();}
		let text;try{text=new TextDecoder('utf-8',{fatal:true,ignoreBOM:true}).decode(data);}catch(_){fail();}
		const doc=strictJson(text);fields(doc,['version','sections']);const sections=doc.sections;
		if(doc.version!==1||!object(sections)||!Object.keys(sections).length||Object.keys(sections).some(k=>!KINDS.includes(k))||(Object.hasOwn(sections,'keyboard')&&Object.hasOwn(sections,'revision'))){fail();}
		for(const [kind,value] of Object.entries(sections)){if(kind==='inventory'){inventory(value);}else{history(value,kind==='revision');}}
		freeze(doc);accepted.add(doc);return doc;
	}
	// 検証済み文書からのみ部分抽出する。出力は暗号化処理へ渡す内部バッファであり、平文ファイルとして公開しない。
	function select(doc,kinds){
		if(!accepted.has(doc)||!Array.isArray(kinds)||!kinds.length||new Set(kinds).size!==kinds.length||kinds.some(k=>typeof k!=='string'||!Object.hasOwn(doc.sections,k))){fail();}
		const sections=Object.create(null);for(const k of kinds){sections[k]=doc.sections[k];}const result=bytes({version:1,sections});decodeDocument(result);return result;
	}
	return Object.freeze({MAX_BYTES,decode:decodeDocument,decodeInventory,select,keymap:image});
})();
