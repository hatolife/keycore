// 選択式復元HTTPのクライアント。ファイル復号と個体に拘束した暗号化転送は別の信頼済み処理が担当する。
function decodeHistoryRestorePreview(data,revision,destination){
	if(!(data instanceof Uint8Array)||data.length<32||String.fromCharCode(...data.subarray(0,4))!=='KCRP'||data[4]!==1||data[7]){throw Error('Invalid restore preview');}
	const v=new DataView(data.buffer,data.byteOffset,data.byteLength),beforeCount=data[5],afterCount=data[6],id=v.getBigUint64(8,true),beforeBytes=v.getUint32(20,true),afterBytes=v.getUint32(24,true),history=data[28],profiles=data[29];
	if(!id||!revision||v.getUint32(16,true)!==revision||!beforeCount||beforeCount>10||!afterCount||afterCount>10||data.length!==32+40*(beforeCount+afterCount)||beforeBytes<32||afterBytes<32||!profiles||history+profiles>10||history!==data[30]||profiles!==data[31]){throw Error('Invalid restore geometry');}
	const decoder=new TextDecoder('utf-8',{fatal:true,ignoreBOM:true});let offset=32;
	function rows(count){
		const entries=[],ids=new Set();
		for(let i=0;i<count;++i){
			const key=v.getUint32(offset,true),flags=data[offset+4],n=data[offset+5],bytes=data.subarray(offset+8,offset+40);offset+=40;
			if(!key||ids.has(key)||flags>15||((flags&2)&&!(flags&1))||n>32||data[offset-34]||data[offset-33]||bytes.subarray(n).some(Boolean)){throw Error('Invalid restore entry');}
			const name=decoder.decode(bytes.subarray(0,n));if(/[\u0000-\u001f\u007f-\u009f]/u.test(name)){throw Error('Invalid restore name');}
			ids.add(key);entries.push(Object.freeze({id:key,flags,name}));
		}
		const p=entries.filter(x=>x.flags&1).length;if(p>profiles||count-p>history||entries.filter(x=>x.flags&2).length!==1){throw Error('Invalid restore counts');}
		return Object.freeze(entries);
	}
	const before=rows(beforeCount),after=rows(afterCount),same=(a,b)=>a.id===b.id&&a.flags===b.flags&&a.name===b.name;
	if(destination){
		const i=before.findIndex(x=>x.id===destination);if(i<0||before[i].flags&14||after.length!==before.length||after[i].id!==destination||after[i].flags&10||(before[i].flags&1)!==(after[i].flags&1)||before.some((x,j)=>j!==i&&!same(x,after[j]))){throw Error('Unexpected restore overwrite');}
	}else{
		const last=Math.max(revision,...before.map(x=>x.id));if(after.length!==before.length+1||before.some((x,i)=>!same(x,after[i]))||after[before.length].id!==last+1||after[before.length].flags&10){throw Error('Unexpected restore insertion');}
	}
	return Object.freeze({id,revision,destination,beforeBytes,afterBytes,history,profiles,before,after});
}
// 同一オリジンの限定経路のみを受理する。暗号文と認証応答を保存しない。
function createHistoryRestoreHttpRequest(csrf){
	if(globalThis.location?.protocol!=='https:'||!globalThis.isSecureContext||typeof csrf!=='string'||!/^[0-9a-f]{32}$/.test(csrf)){throw Error('Secure Manager required');}
	let pending=null;
	async function request(op,body){
		const prepare=op==='prepare',auth=op==='auth-begin',cancel=op==='cancel',result=op==='commit'||op==='status';
		if(pending||!(body instanceof Uint8Array)||!(prepare&&body.length>8&&body.length<=8200||((auth||cancel||result)&&body.length===8))){throw Error('Invalid restore request');}
		const controller=new AbortController();pending=controller;const timer=setTimeout(()=>controller.abort(),120000);
		try{
			const r=await fetch('/api/v1/history-restore-'+op,{method:'POST',headers:{'Content-Type':'application/octet-stream','X-KeyCore-CSRF':csrf},body,credentials:'same-origin',mode:'same-origin',cache:'no-store',redirect:'error',referrerPolicy:'same-origin',signal:controller.signal});
			const length=r.headers.get('Content-Length'),n=Number(length);if(controller.signal.aborted||r.status!==200||r.headers.get('Content-Type')!=='application/octet-stream'||length!==String(n)||!(prepare&&n>=112&&n<=832&&(n-32)%40===0||auth&&n===4||cancel&&n===0||result&&n===1)){throw Error('Invalid restore response');}
			const data=new Uint8Array(await r.arrayBuffer());if(controller.signal.aborted||data.length!==n){data.fill(0);throw Error('Invalid restore length');}return data;
		}finally{clearTimeout(timer);pending=null;body.fill(0);}
	}
	request.abort=()=>{if(pending)pending.abort();};return request;
}
// 操作番号は外部認証トークンではない。結果不明時は照会だけを許可し、確定を再送しない。
function createHistoryRestoreClient(request,reauthenticate){
	if(typeof request!=='function'||typeof reauthenticate!=='function'){throw Error('Invalid restore transport');}
	let active=true,busy=false,stage='idle',view=null,id=0n;
	const uint32=n=>Number.isInteger(n)&&n>=0&&n<=0xffffffff;
	function begin(...stages){if(!active||busy||!stages.includes(stage)){throw Error('Restore unavailable');}busy=true;}
	function current(){if(!active){throw Error('Stale restore session');}}
	function clear(next){view=null;id=0n;stage=next;}
	async function post(op,body){let r;try{current();r=await request(op,body);current();if(!(r instanceof Uint8Array)){throw Error('Invalid restore response');}return r;}catch(e){if(r instanceof Uint8Array)r.fill(0);throw e;}finally{body.fill(0);}}
	function target(){const b=new Uint8Array(8);new DataView(b.buffer).setBigUint64(0,id,true);return b;}
	function result(data){try{if(data.length!==1||data[0]<1||data[0]>10){throw Error('Invalid restore result');}const code=data[0];if(code===1){stage='pending';}else{clear(code===10?'retired':'idle');}return code;}finally{data.fill(0);}}
	async function prepare(revision,destination,encrypted){
		if(!uint32(revision)||!revision||!uint32(destination)||!(encrypted instanceof Uint8Array)||!encrypted.length||encrypted.length>8192||!(encrypted[0]&128)){throw Error('Invalid encrypted restore data');}
		begin('idle');stage='retired';let r;
		try{const body=new Uint8Array(8+encrypted.length),v=new DataView(body.buffer);v.setUint32(0,revision,true);v.setUint32(4,destination,true);body.set(encrypted,8);r=await post('prepare',body);view=decodeHistoryRestorePreview(r,revision,destination);id=view.id;stage='reserved';return view;}
		finally{if(r)r.fill(0);busy=false;}
	}
	async function authenticate(selected){
		if(selected!==view||!view){throw Error('Invalid restore selection');}begin('reserved');stage='cancelOnly';let r;
		try{r=await post('auth-begin',target());if(r.length!==4){throw Error('Invalid restore challenge');}const attempt=new DataView(r.buffer,r.byteOffset,r.byteLength).getUint32(0,true);r.fill(0);if(!attempt||!await reauthenticate(attempt)){return false;}current();stage='authorized';return true;}
		finally{if(r)r.fill(0);busy=false;}
	}
	async function commit(selected,confirmed){
		if(selected!==view||!view||confirmed!==true){throw Error('Restore confirmation required');}begin('authorized');stage='uncertain';
		try{return result(await post('commit',target()));}finally{busy=false;}
	}
	async function status(){begin('pending','uncertain');stage='uncertain';try{return result(await post('status',target()));}finally{busy=false;}}
	async function cancel(){begin('reserved','authorized','cancelOnly');stage='uncertain';let r;try{r=await post('cancel',target());if(r.length){throw Error('Invalid cancellation');}clear('idle');}finally{if(r)r.fill(0);busy=false;}}
	return {prepare,authenticate,commit,status,cancel,state:()=>stage,invalidate(){active=false;clear('retired');if(typeof request.abort==='function')request.abort();}};
}
if(typeof module!=='undefined'&&module.exports){module.exports={decodeHistoryRestorePreview,createHistoryRestoreHttpRequest,createHistoryRestoreClient};}
