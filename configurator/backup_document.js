// 暗号学的検証を終えた平文だけを受け取る。通信・永続化・暗号処理は行わない。
const RecoveryBackup=(()=>{
	const MAX_BYTES=2*1024*1024, MAX_HISTORY=256*1024, MAX_INVENTORY=1024*1024, MAX_IMAGE=16+4*8192;
	const KINDS=['keyboard','revision','inventory'];
	const PASSKEYS=['fido2-discoverable','fido2-nondiscoverable','u2f'];
	const TYPES=[...PASSKEYS,'fido-pin','manager-pin','totp','hotp'];
	const SOURCES=['device','user','backup','host'];
	const TIMES=['created_at','registered_at','first_seen_at','last_verified_at','replaced_at','deleted_at','last_used_at'];
	const STATES=['pending','registered','old-registration-removed','deferred','not-required'];
	const accepted=new WeakSet(),offlineAccepted=new WeakSet();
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
	function inventory(doc,allowV4=false){
		if(doc?.version===4&&!allowV4){fail();}
		fields(doc,doc?.version===4?['version','items','replacements','device_ids']:doc?.version===3?['version','items','replacements']:['version','items']);
		if(![1,2,3,4].includes(doc.version)||!Array.isArray(doc.items)||doc.items.length>1024||bytes(doc).length>MAX_INVENTORY){fail();}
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
		if(doc.version===4){
			const mapping=doc.device_ids;if(!object(mapping)||Object.keys(mapping).length>items.size){fail();}
			for(const [key,id] of Object.entries(mapping)){if(!items.has(key)||typeof id!=='string'||id.length!==36||!/^kc1-[0-9a-f]{32}$/.test(id)||id==='kc1-'+'0'.repeat(32)){fail();}}
		}
		if(doc.version<3){return;}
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
	// 本体のSS44 KCH/KCE v1/v2は旧PC履歴とは別の版2セクションで収録する。
	function deviceHistory(doc,single){
		fields(doc,['version','image']);
		const board=0x53533434,imageBytes=1952,entryBytes=64+imageBytes,maxEntries=10,sizes=single?[2032,3152]:[20192];
		if(doc.version!==2||typeof doc.image!=='string'||!sizes.some(size=>doc.image.length===4*Math.ceil(size/3))){fail();}
		let raw;try{raw=atob(doc.image);}catch(_){fail();}
		if(!sizes.includes(raw.length)||btoa(raw)!==doc.image){fail();}
		const data=Uint8Array.from(raw,c=>c.charCodeAt(0));
		const view=new DataView(data.buffer),u32=p=>view.getUint32(p,true),u16=p=>view.getUint16(p,true),zero=(p,n)=>!data.subarray(p,p+n).some(x=>x);
		const magic=(p,s)=>Array.from(s,(c,i)=>data[p+i]===c.charCodeAt(0)).every(Boolean);
		const checkParts=(k,n,x)=>{
			const d=k+896;
			if(n<16||n>1040||(n-16)%32||x>1112){fail();}
			const map=decode(data.subarray(k,d));
			if(map.board!==board||map.keys!==44||map.layers!==5||!magic(d,'KCTD')||data[d+4]!==1||data[d+5]!==5||u16(d+6)!==44||u32(d+8)!==board||u32(d+n-4)!==crc32(data.subarray(d,d+n-4))){fail();}
			let previous=-1;
			for(let q=d+12;q<d+n-4;q+=32){
				const key=u16(q),layer=data[q+2],count=data[q+4],mask=data[q+5],index=44*layer+key;
				if(key>=44||layer>=5||data[q+3]||count<1||count>3||mask>=(1<<(count-1))||index<=previous){fail();}
				previous=index;
				for(let i=0;i<6;i++){
					const at=q+8+4*i,used=i<count||i===3||(i>=4&&(mask&(1<<(i-4))));
					if(used?(!validate(Array.from(data.subarray(at,at+4)),5)||data[at+3]!==0):!zero(at,4)){fail();}
				}
			}
			if(x){KeyCoreInputExtensions.decode(data.subarray(d+n,d+n+x),{board,keys:44,layers:5,reserved:(1n<<18n)|(1n<<20n)|(1n<<21n)});}
		};
		const checkImage=(p,version)=>{
			if(!magic(p,'KCHI')||data[p+4]!==version||!zero(p+5,3)||u32(p+8)!==896){fail();}
			const n=u32(p+12),x=version===2?u32(p+16):0,k=p+(version===2?24:16),end=k+896+n+x,limit=p+(version===2?3072:1952);
			if(end>limit||(version===2&&!zero(p+20,4))||!zero(end,limit-end)){fail();}
			checkParts(k,n,x);
		};
		const entry=(p,compact=false)=>{
			const id=u32(p),flags=data[p+4],length=data[p+5];
			if(!id||flags>=16||((flags&2)&&!(flags&1))||length>32||!zero(p+6,2)||!zero(p+8+length,(compact?32:56)-length)||(compact&&!zero(p+48,16))){fail();}
			let name;try{name=new TextDecoder('utf-8',{fatal:true,ignoreBOM:true}).decode(data.subarray(p+8,p+8+length));}catch(_){fail();}
			for(const c of name){const n=c.codePointAt(0);if(n<32||(n>=0x7f&&n<=0x9f)){fail();}}
			return {id,name,profile:!!(flags&1),active:!!(flags&2),protected:!!(flags&4),recovery_required:!!(flags&8)};
		};
		try{
			if(single){
				const version=data[3],size=version===2?3072:1952;
				if(!magic(0,'KCE')||![1,2].includes(version)||data.length!==80+size||u32(4)!==board||u32(8)!==size||u32(12)){fail();}
				checkImage(80,version);return {board,items:[entry(16)]};
			}
			const revision=u32(8),history=u32(12),profiles=u32(16),count=u32(20);
			const version=data[3],size=u32(24),items=[];
			if(!magic(0,'KCH')||![1,2].includes(version)||u32(4)!==board||!revision||!profiles||history+profiles>maxEntries||count<1||count>maxEntries||u32(28)){fail();}
			if(version===1){
				if(size!==imageBytes||!zero(32+count*entryBytes,(maxEntries-count)*entryBytes)){fail();}
				for(let i=0;i<count;i++){const p=32+i*entryBytes;items.push(entry(p));checkImage(p+64,1);}
			}else{
				if(size<32||size>data.length||!zero(size,data.length-size)){fail();}
				let p=32;
				for(let i=0;i<count;i++){
					if(p+960>size){fail();}const n=u32(p+40),x=u32(p+44),end=p+960+n+x;
					if(end>size){fail();}items.push(entry(p,true));checkParts(p+64,n,x);p=end;
				}
				if(p!==size){fail();}
			}
			const profileCount=items.filter(e=>e.profile).length;
			if(new Set(items.map(e=>e.id)).size!==count||items.filter(e=>e.active).length!==1||profileCount>profiles||count-profileCount>history){fail();}
			return {board,revision,history_limit:history,profile_limit:profiles,items};
		}finally{data.fill(0);}
	}
	function freeze(value){if(value!==null&&typeof value==='object'){for(const v of Object.values(value)){freeze(v);}Object.freeze(value);}return value;}
	// 本体Secure台帳の読み取りにも同じ厳格な形式検査を使用する。
	function decodeInventoryInternal(data,allowV4){
		if(!(data instanceof Uint8Array)||!data.length||data.length>MAX_INVENTORY){fail();}
		let text;try{text=new TextDecoder('utf-8',{fatal:true,ignoreBOM:true}).decode(data);}catch(_){fail();}
		const doc=strictJson(text);inventory(doc,allowV4);return freeze(doc);
	}
	function decodeInventory(data){return decodeInventoryInternal(data,false);}
	// 評価用の明示入口。通常のManager・バックアップ読取りから呼ばない。
	function decodeInventoryEvaluation(data){return decodeInventoryInternal(data,true);}
	// 復旧HTMLの参照・再暗号化だけにv4を許可し、通常経路に検証済み判定を流用しない。
	function decodeDocumentInternal(data,offline){
		if(!(data instanceof Uint8Array)||!data.length||data.length>MAX_BYTES){fail();}
		let text;try{text=new TextDecoder('utf-8',{fatal:true,ignoreBOM:true}).decode(data);}catch(_){fail();}
		const doc=strictJson(text);fields(doc,['version','sections']);const sections=doc.sections;
		if(doc.version!==1||!object(sections)||!Object.keys(sections).length||Object.keys(sections).some(k=>!KINDS.includes(k))||(Object.hasOwn(sections,'keyboard')&&Object.hasOwn(sections,'revision'))){fail();}
		for(const [kind,value] of Object.entries(sections)){if(kind==='inventory'){inventory(value,offline);}else if(value?.version===2){deviceHistory(value,kind==='revision');}else{history(value,kind==='revision');}}
		freeze(doc);(offline?offlineAccepted:accepted).add(doc);return doc;
	}
	function decodeDocument(data){return decodeDocumentInternal(data,false);}
	function decodeOffline(data){return decodeDocumentInternal(data,true);}
	// 全履歴の検証後に指定IDの64B管理情報とKCHIだけをKCEとして取り出す。
	function extractDeviceEntry(doc,id){
		if(!integer(id,1,0xffffffff)){fail();}
		const info=deviceHistory(doc,false),index=info.items.findIndex(item=>item.id===id);
		if(index<0){fail();}
		const data=Uint8Array.from(atob(doc.image),c=>c.charCodeAt(0)),out=new Uint8Array(data[3]===2?3152:2032);
		try{
			const v=new DataView(out.buffer),version=data[3];out.set([75,67,69,version]);v.setUint32(4,info.board,true);v.setUint32(8,out.length-80,true);
			if(version===1){const p=32+2016*index;out.set(data.subarray(p,p+2016),16);}
			else{
				const source=new DataView(data.buffer);let p=32;
				for(let i=0;i<index;i++){p+=960+source.getUint32(p+40,true)+source.getUint32(p+44,true);}
				const n=source.getUint32(p+40,true),x=source.getUint32(p+44,true);
				out.set(data.subarray(p,p+40),16);out.set([75,67,72,73,2],80);
				v.setUint32(88,896,true);v.setUint32(92,n,true);v.setUint32(96,x,true);out.set(data.subarray(p+64,p+960+n+x),104);
			}
			const result={version:2,image:btoa(String.fromCharCode(...out))};deviceHistory(result,true);return result;
		}finally{data.fill(0);out.fill(0);}
	}
	// 検証済み文書からのみ部分抽出する。出力は暗号化処理へ渡す内部バッファであり、平文ファイルとして公開しない。
	function selectInternal(doc,kinds,entryId,offline){
		if(!(offline?offlineAccepted:accepted).has(doc)||!Array.isArray(kinds)||!kinds.length||new Set(kinds).size!==kinds.length||kinds.some(k=>typeof k!=='string'||!Object.hasOwn(doc.sections,k))){fail();}
		if(entryId!==null&&(!kinds.includes('keyboard')||doc.sections.keyboard.version!==2)){fail();}
		const sections=Object.create(null);
		for(const k of kinds){if(k==='keyboard'&&entryId!==null){sections.revision=extractDeviceEntry(doc.sections[k],entryId);}else{sections[k]=doc.sections[k];}}
		const result=bytes({version:1,sections});
		try{decodeDocumentInternal(result,offline);return result;}
		catch(error){result.fill(0);throw error;}
	}
	function select(doc,kinds,entryId=null){return selectInternal(doc,kinds,entryId,false);}
	function selectOffline(doc,kinds,entryId=null){return selectInternal(doc,kinds,entryId,true);}
	const offline=Object.freeze({decode:decodeOffline,select:selectOffline});
	return Object.freeze({MAX_BYTES,decode:decodeDocument,decodeInventory,decodeInventoryEvaluation,select,keymap:image,deviceHistory,offline});
})();
