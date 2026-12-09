// Secure Managerの同一オリジン通信専用。要求・応答の機密バイト列は使用後に消去する。
const KeyCoreOathManager=(()=>{
	const importer=typeof module!=='undefined'&&module.exports?require('./oath-import.js'):KeyCoreOathImport;
	const prefix='/api/v1/oath-',paths=new Set(['list','bindings','feature-status','feature-lock','prepare','auth-begin','commit','cancel'].map(x=>prefix+x).concat('/api/v1/owner-authenticate'));
	const maxId=0xffffffffffffffffn,maxList=12+5*(21+512),maxBindings=4096,decoder=new TextDecoder('utf-8',{fatal:true,ignoreBOM:true});
	const fail=()=>{throw Error('OATH操作を確認できませんでした。');};
	const view=b=>new DataView(b.buffer,b.byteOffset,b.byteLength);
	const validId=id=>typeof id==='bigint'&&id>0n&&id<=maxId;
	const validGeneration=g=>Number.isInteger(g)&&g>0&&g<=0xffffffff;
	// 現在のUI経路が供給できる証拠の範囲だけを許可する。本体の判定は別途必須。
	function canOutput(row,bit){const p=importer.validatePolicy(row?.policy);return !!(p.enabled&bit);}
	function idFrame(id){if(!validId(id))fail();const b=new Uint8Array(8);view(b).setBigUint64(0,id,true);return b;}
	function decodeList(b){
		if(!(b instanceof Uint8Array)||b.length<12||b.length>maxList||b[0]!==75||b[1]!==67||b[2]!==79||b[3]!==76||![1,2].includes(b[4])||b[5]>5||b[6]||b[7])fail();
		const v=view(b),generation=v.getUint32(8,true),rows=[],ids=new Set();let at=12;const header=b[4]===2?21:18;
		if(!generation)fail();
		for(let i=0;i<b[5];++i){
			if(at+header>b.length)fail();
			const id=v.getBigUint64(at,true),kind=b[at+8],hash=b[at+9],digits=b[at+10],flags=b[at+11],period=v.getUint16(at+12,true),issuerSize=v.getUint16(at+14,true),accountSize=v.getUint16(at+16,true);const policy=importer.validatePolicy(header===21?{enabled:b[at+18],fresh:b[at+19],physical:b[at+20]}:undefined);at+=header;
			if(!validId(id)||ids.has(id)||kind>1||hash>2||![6,8].includes(digits)||flags>1||issuerSize>256||!accountSize||accountSize>256||at+issuerSize+accountSize>b.length||(kind===0?(period<15||period>120||flags!==0):period!==0))fail();
			const issuer=decoder.decode(b.subarray(at,at+issuerSize));at+=issuerSize;const account=decoder.decode(b.subarray(at,at+accountSize));at+=accountSize;
			if(/[\u0000-\u001f\u007f-\u009f]/u.test(issuer+account))fail();
			ids.add(id);rows.push(Object.freeze({id,type:kind===0?'totp':'hotp',algorithm:['SHA1','SHA256','SHA512'][hash],digits,exhausted:flags===1,period,issuer,account,policy}));
		}
		if(at!==b.length)fail();return Object.freeze({generation,rows:Object.freeze(rows)});
	}
	// KCOBの固定長・正規順・ID参照・保存世代を検証する。
	function decodeBindings(b,catalog){
		if(!(b instanceof Uint8Array)||b.length<38||b.length>maxBindings||!catalog||b[12]!==75||b[13]!==67||b[14]!==79||b[15]!==66||b[16]!==1||b[19])fail();
		const v=view(b),generation=v.getUint32(0,true),allowed=v.getBigUint64(4,true),layers=b[17],keys=b[18],board=v.getUint32(20,true),count=v.getUint16(24,true),capacity=v.getUint16(26,true),entries=[];
		if(!validGeneration(generation)||generation!==catalog.generation||!board||!layers||layers>32||!keys||keys>64||(allowed>>BigInt(keys))||!capacity||capacity>2048||count>capacity||b.length!==28+10*capacity)fail();
		let previous=-1;for(let i=0;i<capacity;++i){
			const at=28+10*i;if(i>=count){if(b.subarray(at,at+10).some(x=>x))fail();continue;}
			const layer=b[at],key=b[at+1],id=v.getBigUint64(at+2,true),position=layer*64+key;
			if(layer>=layers||key>=keys||!(allowed&(1n<<BigInt(key)))||position<=previous||!validId(id)||!catalog.rows.some(r=>r.id===id))fail();
			previous=position;entries.push(Object.freeze({layer,key,id}));
		}
		return Object.freeze({generation,board,allowed,layers,keys,capacity,entries:Object.freeze(entries)});
	}
	// バイナリ応答の長さを検査してから読み込む。所有者認証以外は短い期限を使用する。
	function createHttpRequest(csrf){
		if(globalThis.location?.protocol!=='https:'||globalThis.isSecureContext!==true||typeof csrf!=='string'||!/^[0-9a-f]{32}$/.test(csrf))fail();
		let pending=null;
		async function request(path,body){
			if(pending||!paths.has(path)||!(body instanceof Uint8Array)||body.length>677)fail();
			const controller=new AbortController();pending=controller;const timer=setTimeout(()=>controller.abort(),path==='/api/v1/owner-authenticate'?120000:5000);
			try{
				const r=await fetch(path,{method:'POST',headers:{'Content-Type':'application/octet-stream','X-KeyCore-CSRF':csrf},body,credentials:'same-origin',mode:'same-origin',cache:'no-store',redirect:'error',referrerPolicy:'no-referrer',signal:controller.signal});
				const length=r.headers.get('Content-Length');if(controller.signal.aborted||r.status!==200||r.headers.get('Content-Type')!=='application/octet-stream'||!length||!/^(0|[1-9][0-9]{0,3})$/.test(length)||Number(length)>(path===prefix+'bindings'?maxBindings:maxList))fail();
				const data=new Uint8Array(await r.arrayBuffer());if(controller.signal.aborted||data.length!==Number(length)){data.fill(0);fail();}return data;
			}finally{clearTimeout(timer);pending=null;body.fill(0);}
		}
		request.abort=()=>{if(pending)pending.abort();};return request;
	}
	// clientは一度に1操作だけを許可する。登録・削除・同期・コード取得は同じ予約手順を使用する。
	function createClient(request,{wall=()=>Date.now(),monotonic=()=>performance.now()}={}){
		if(typeof request!=='function')fail();let epoch=0,busy=false,catalog=null,bindings=null,lastCode=null,pendingPassword=null,featureTarget=0n,featureUntil=0,preparedExpected=null;
		function wipeCode(){if(lastCode)lastCode.fill(0);lastCode=null;}
		function invalidate(){++epoch;if(pendingPassword)pendingPassword.fill(0);pendingPassword=null;featureTarget=0n;featureUntil=0;preparedExpected=null;catalog=bindings=null;wipeCode();if(typeof request.abort==='function')request.abort();}
		function current(e){if(e!==epoch)fail();}
		async function send(e,path,body,min,max=min){
			let data;try{current(e);data=await request(path,body);current(e);if(!(data instanceof Uint8Array)||data.length<min||data.length>max)fail();return data;}catch(error){if(data instanceof Uint8Array)data.fill(0);throw error;}finally{body.fill(0);}
		}
		async function refresh(){
			if(busy||featureTarget)return null;busy=true;catalog=bindings=null;wipeCode();const e=epoch;
			try{const data=await send(e,prefix+'list',new Uint8Array(0),12,maxList);try{catalog=decodeList(data);return catalog;}finally{data.fill(0);}}catch{return null;}finally{busy=false;}
		}
		async function refreshBindings(){
			if(busy||featureTarget||!catalog)return null;busy=true;bindings=null;wipeCode();const e=epoch;
			try{const data=await send(e,prefix+'bindings',new Uint8Array(0),38,maxBindings);try{bindings=decodeBindings(data,catalog);return bindings;}finally{data.fill(0);}}catch{return null;}finally{busy=false;}
		}
		function validPassword(b){return b instanceof Uint8Array&&b.length>=8&&b.length<=128;}
		// 応答を準備時に固定したID・方式・桁数に照合する。機密バイト列は呼出し側で消去する。
		function decodeReply(reply,expected){
			const id=view(reply).getBigUint64(0,true),digits=reply[8];if(reply.length!==9+digits||![0,6,8].includes(digits))fail();
			if(expected.kind==='register'){if(!validId(id)||digits)fail();return {status:'saved',id};}
			if(expected.kind==='read'){
				if(id!==expected.id||digits!==expected.digits||!reply.subarray(9).every(x=>x>=48&&x<=57))fail();lastCode=reply.slice(9);return {status:'code',code:lastCode,mode:expected.mode};
			}
			if(id||digits)fail();return {status:expected.kind==='physical'?'physical-ready':'saved'};
		}
		// 成功応答が不明ならcommitを再送しない。事前失敗時だけ既知の予約を取消する。
		async function operate(body,password,expected,{maxPrepareMs=null,prepareOnly=false}={}){
			let target=0n,dispatched=false;const e=epoch;
			if(busy||featureTarget||!validPassword(password)){body.fill(0);if(password instanceof Uint8Array)password.fill(0);return {status:'denied'};}
			busy=true;pendingPassword=password;wipeCode();catalog=bindings=null;
			try{
				const start=monotonic(),prepared=await send(e,prefix+'prepare',body,8);try{target=view(prepared).getBigUint64(0,true);}finally{prepared.fill(0);}if(!validId(target))fail();
				const elapsed=monotonic()-start;if(maxPrepareMs!==null&&(!Number.isFinite(elapsed)||elapsed<0||elapsed>maxPrepareMs))fail();
				const challenge=await send(e,prefix+'auth-begin',idFrame(target),4);
				try{if(!view(challenge).getUint32(0,true))fail();const auth=new Uint8Array(4+password.length);auth.set(challenge);auth.set(password,4);password.fill(0);await send(e,'/api/v1/owner-authenticate',auth,0);}finally{challenge.fill(0);}
				current(e);if(prepareOnly){const age=monotonic()-start;if(!Number.isFinite(age)||age<0||age>=30000)fail();featureTarget=target;featureUntil=start+30000;preparedExpected=expected;return {status:'prepared'};}dispatched=true;const reply=await send(e,prefix+'commit',idFrame(target),9,17);
				try{return decodeReply(reply,expected);}finally{reply.fill(0);}
			}catch{
				if(!dispatched&&target&&e===epoch){try{await send(e,prefix+'cancel',idFrame(target),0);}catch{}}
				return {status:dispatched?'unknown':'denied'};
			}finally{password.fill(0);if(pendingPassword===password)pendingPassword=null;body.fill(0);busy=false;}
		}
		function reject(password,record){if(password instanceof Uint8Array)password.fill(0);if(record?.secret instanceof Uint8Array)record.secret.fill(0);return Promise.resolve({status:'denied'});}
		function register(record,password,confirmed){
			if(busy||confirmed!==true||!catalog||!validGeneration(catalog.generation))return reject(password,record);
			let encoded,body;try{encoded=importer.encodeRegistration(record);body=new Uint8Array(677);body[0]=1;view(body).setUint32(1,catalog.generation,true);body.set(encoded,5);return operate(body,password,{kind:'register'});}catch{if(body)body.fill(0);return reject(password,record);}finally{if(encoded)encoded.fill(0);if(record?.secret instanceof Uint8Array)record.secret.fill(0);}
		}
		function remove(row,password,confirmed){
			if(busy||confirmed!==true||!catalog?.rows.includes(row))return reject(password);
			const b=new Uint8Array(13);b[0]=2;view(b).setUint32(1,catalog.generation,true);view(b).setBigUint64(5,row.id,true);return operate(b,password,{kind:'delete'});
		}
		// 対象世代と固定IDを変更内容・明示確認に拘束する。シードは受け取らない。
		function changePolicy(row,policy,password,confirmed){
			if(busy||confirmed!==true||!catalog?.rows.includes(row))return reject(password);
			let p;try{p=importer.validatePolicy(policy);}catch{return reject(password);}
			const b=new Uint8Array(17);b[0]=10;view(b).setUint32(1,catalog.generation,true);view(b).setBigUint64(5,row.id,true);b.set([p.enabled,p.fresh,p.physical,1],13);return operate(b,password,{kind:'policy'});
		}
		// 追加再認証は選択項目だけに許可し、コードを返さない。
		function authorizePhysical(row,password,confirmed){
			if(busy||confirmed!==true||!catalog?.rows.includes(row)||row.exhausted||!canOutput(row,4)||!(importer.validatePolicy(row.policy).fresh&4))return reject(password);
			const b=new Uint8Array(9);b[0]=11;view(b).setBigUint64(1,row.id,true);return operate(b,password,{kind:'physical'});
		}
		function setBinding(layer,key,row,password,confirmed){
			if(busy||confirmed!==true||!catalog||!bindings||bindings.generation!==catalog.generation||!Number.isInteger(layer)||layer<0||layer>=bindings.layers||!Number.isInteger(key)||key<0||key>=bindings.keys||!(bindings.allowed&(1n<<BigInt(key)))||(row!==null&&(!catalog.rows.includes(row)||!canOutput(row,4))))return reject(password);
			const id=row===null?0n:row.id,old=bindings.entries.find(e=>e.layer===layer&&e.key===key);
			if((old?.id||0n)===id||(!old&&bindings.entries.length>=bindings.capacity))return reject(password);
			const b=new Uint8Array(15);b[0]=6;view(b).setUint32(1,bindings.generation,true);view(b).setBigUint64(5,id,true);b[13]=layer;b[14]=key;return operate(b,password,{kind:'binding'});
		}
		// 解除の確定は本体での新規物理承認後に明示的に行う。
		function prepareFeature(password){return operate(new Uint8Array([7]),password,{kind:'feature'},{prepareOnly:true});}
		async function finishPrepared(kind,confirmed){
			if(busy||!featureTarget||preparedExpected?.kind!==kind||confirmed!==true)return {status:'denied'};
			const target=featureTarget,until=featureUntil,e=epoch,expected=preparedExpected;featureTarget=0n;featureUntil=0;preparedExpected=null;busy=true;
			let dispatched=false;try{
				const now=monotonic();if(!Number.isFinite(now)||now<until-30000||now>=until){await send(e,prefix+'cancel',idFrame(target),0);return {status:'denied'};}
				dispatched=true;const reply=await send(e,prefix+'commit',idFrame(target),9,kind==='read'?17:9);try{return decodeReply(reply,expected);}finally{reply.fill(0);}
			}catch{return {status:dispatched?'unknown':'denied'};}finally{busy=false;}
		}
		function finishFeature(confirmed){return finishPrepared('feature',confirmed);}
		function finishRead(confirmed){return finishPrepared('read',confirmed);}
		async function cancelPrepared(kind){
			if(busy||!featureTarget||preparedExpected?.kind!==kind)return false;const target=featureTarget,e=epoch;featureTarget=0n;featureUntil=0;preparedExpected=null;busy=true;
			try{await send(e,prefix+'cancel',idFrame(target),0);return true;}catch{return false;}finally{busy=false;}
		}
		function cancelFeature(){return cancelPrepared('feature');}
		function cancelRead(){return cancelPrepared('read');}
		async function featureState(lock=false){
			if(busy||(!lock&&featureTarget))return null;busy=true;wipeCode();const e=epoch;
			if(lock){featureTarget=0n;featureUntil=0;preparedExpected=null;catalog=bindings=null;}
			try{const b=await send(e,prefix+(lock?'feature-lock':'feature-status'),new Uint8Array(0),1);try{if(b[0]>2||(lock&&b[0]===2))fail();return b[0];}finally{b.fill(0);}}catch{return null;}finally{busy=false;}
		}
		function synchronize(password,confirmed){
			if(busy||confirmed!==true)return reject(password);const utc=wall();if(!Number.isSafeInteger(utc)||utc<0)return reject(password);
			const b=new Uint8Array(13);b[0]=3;view(b).setBigUint64(1,BigInt(utc),true);view(b).setUint32(9,1000,true);return operate(b,password,{kind:'sync'},{maxPrepareMs:1000});
		}
		function read(row,mode,password,confirmed){
			if(busy||confirmed!==true||!catalog?.rows.includes(row)||row.exhausted||!['display','copy'].includes(mode)||!canOutput(row,mode==='display'?1:2))return reject(password);
			const physical=!!(importer.validatePolicy(row.policy).physical&(mode==='display'?1:2));
			const b=new Uint8Array(9);b[0]=(mode==='display'?4:5)+(physical?4:0);view(b).setBigUint64(1,row.id,true);return operate(b,password,{kind:'read',id:row.id,digits:row.digits,mode},{prepareOnly:physical});
		}
		return Object.freeze({refresh,refreshBindings,setBinding,register,remove,changePolicy,authorizePhysical,synchronize,read,finishRead,cancelRead,invalidate,wipeCode,prepareFeature,finishFeature,cancelFeature,featureState});
	}
	return Object.freeze({createHttpRequest,createClient,decodeList,decodeBindings,canOutput});
})();
if(typeof module!=='undefined'&&module.exports){module.exports=KeyCoreOathManager;}
