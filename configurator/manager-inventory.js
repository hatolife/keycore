// Secure認証済みの要求関数を受け取る。通信の自動再送・外部送信・永続キャッシュは行わない。
function createInventoryManager(request,decodeInventory){
	if(typeof request!=='function'||typeof decodeInventory!=='function'){throw Error('Invalid inventory manager configuration');}
	const prefix='/api/v1/inventory-',encoder=new TextEncoder();
	let epoch=0,busy=false,snapshot=null;
	function current(e){if(e!==epoch){throw Error('Stale session');}}
	function valid(value,max){return typeof value==='string'&&Array.from(value).length<=max&&!Array.from(value).some(c=>{const n=c.codePointAt(0);return n<32||(n>=0xd800&&n<=0xdfff);});}
	async function load(e){
		current(e);const raw=await request(prefix+'read',new Uint8Array(0));
		try{
			current(e);if(!(raw instanceof Uint8Array)||raw.length<5||raw.length>4100){throw Error('Invalid inventory response');}
			const generation=new DataView(raw.buffer,raw.byteOffset,raw.byteLength).getUint32(0,true);
			if(!generation){throw Error('Invalid inventory generation');}
			const inventory=decodeInventory(raw.subarray(4));
			current(e);snapshot=Object.freeze({generation,inventory});return snapshot;
		}finally{if(raw instanceof Uint8Array){raw.fill(0);}}
	}
	async function refresh(){
		if(busy){return null;}busy=true;snapshot=null;const e=epoch;
		try{return await load(e);}catch(_){return null;}finally{busy=false;}
	}
	function invalidate(){++epoch;snapshot=null;if(typeof request.abort==='function')request.abort();}
	async function edit(view,expected,comment,label){
		if(busy||!snapshot||view!==snapshot||!expected||typeof expected.id!=='string'||!/^[0-9a-f]{32}$/.test(expected.id)||expected.id.length!==32||!valid(comment,512)||!valid(label,128)){return {status:'denied',view:null};}
		const item=snapshot.inventory.items.find(i=>i.id===expected.id);
		if(!item||!['fido2-discoverable','fido2-nondiscoverable','u2f'].includes(item.kind)||JSON.stringify(item)!==JSON.stringify(expected)){return {status:'denied',view:null};}
		busy=true;const e=epoch,generation=snapshot.generation;snapshot=null;
		const c=encoder.encode(comment),l=encoder.encode(label),body=new Uint8Array(40+c.length+l.length),wire=new DataView(body.buffer);
		wire.setUint32(0,generation,true);body.set(encoder.encode(item.id),4);wire.setUint16(36,c.length,true);wire.setUint16(38,l.length,true);body.set(c,40);body.set(l,40+c.length);c.fill(0);l.fill(0);
		try{
			current(e);const response=await request(prefix+'metadata-edit',body);
			try{current(e);if(!(response instanceof Uint8Array)||response.length!==0){throw Error('Invalid edit response');}}finally{if(response instanceof Uint8Array){response.fill(0);}}
			try{return {status:'saved',view:await load(e)};}catch(_){return {status:e===epoch?'saved':'unknown',view:null};}
		}catch(_){return {status:'unknown',view:null};}finally{body.fill(0);busy=false;}
	}
	return {refresh,edit,invalidate};
}
// 画面終了・切断・ログアウト時はclearを呼ぶ。編集後は本体から取得した記録だけを表示する。
function mountInventoryManager(root,client,render=renderRecoveryInventory,onBusy=()=>{}){
	const doc=root.ownerDocument,section=doc.createElement('section'),button=doc.createElement('button'),status=doc.createElement('p'),table=doc.createElement('div');
	button.type='button';button.textContent='認証情報台帳を取得';status.setAttribute('role','status');status.textContent='未取得';section.append(button,status,table);root.replaceChildren(section);
	let active=true,busy=false,view=null;
	function reset(){view=null;render(table,null);}
	function show(next){
		view=next;render(table,next?next.inventory:null,null,next?(expected,comment,label)=>update(next,expected,comment,label):null);
	}
	async function update(selected,expected,comment,label){
		if(!active||busy||selected!==view){return;}
		busy=true;button.disabled=true;onBusy(true);reset();status.textContent='保存中';
		try{
			const result=await client.edit(selected,expected,comment,label);if(!active){return;}
			show(result.view);
			status.textContent=result.status==='saved'?(result.view?'保存しました。':'保存しました。台帳を手動で再取得してください。'):'更新結果を確認できません。再送せず台帳を手動で再取得してください。';
		}catch(_){if(active){status.textContent='更新結果不明。再送せず台帳を手動で再取得してください。';}}
		finally{busy=false;if(active){button.disabled=false;onBusy(false);}}
	}
	button.onclick=async()=>{
		if(!active||busy){return;}busy=true;button.disabled=true;onBusy(true);reset();status.textContent='取得中';
		try{const next=await client.refresh();if(active){show(next);status.textContent=next?'取得しました。':'取得できませんでした。再接続または再取得してください。';}}
		catch(_){if(active){status.textContent='取得できませんでした。';}}finally{busy=false;if(active){button.disabled=false;onBusy(false);}}
	};
	function clear(){if(!active){return;}active=false;client.invalidate();reset();root.replaceChildren();doc.defaultView?.removeEventListener('pagehide',clear);}
	doc.defaultView?.addEventListener('pagehide',clear);
	return {clear};
}
// 本体の限定台帳経路へ接続する。再送せず、終了時に通信を中止する。
function createInventoryHttpRequest(csrf,actions=false){
	if(globalThis.location?.protocol!=='https:'||!globalThis.isSecureContext||typeof csrf!=='string'||!/^[0-9a-f]{32}$/.test(csrf)){throw Error('Secure Manager required');}
	const formats=actions===true?new Map([
		['/api/v1/inventory-import-prepare',[17,8]],['/api/v1/inventory-recheck-prepare',[37,8]],
		['/api/v1/inventory-action-auth-begin',[8,4]],['/api/v1/inventory-action-cancel',[8,0]],['/api/v1/inventory-action-commit',[8,0]],
	]):null;
	let pending=null;
	async function request(path,body){
		const format=formats?.get(path);
		const read=path==='/api/v1/inventory-read',edit=path==='/api/v1/inventory-metadata-edit';
		if(pending||!(body instanceof Uint8Array)||!(read&&body.length===0||edit&&body.length>=40&&body.length<=2600||format&&body.length===format[0])){throw Error('Invalid request');}
		const controller=new AbortController();pending=controller;const timer=setTimeout(()=>controller.abort(),120000);
		try{
			const r=await fetch(path,{method:'POST',headers:{'Content-Type':'application/octet-stream','X-KeyCore-CSRF':csrf},body,credentials:'same-origin',mode:'same-origin',cache:'no-store',redirect:'error',referrerPolicy:'same-origin',signal:controller.signal});
			const length=r.headers.get('Content-Length'),size=Number(length);
			if(controller.signal.aborted||r.status!==200||r.headers.get('Content-Type')!=='application/octet-stream'||!length||!/^(0|[1-9][0-9]{0,3})$/.test(length)||!(read&&size>=5&&size<=4100||edit&&size===0||format&&size===format[1])){throw Error('Invalid response');}
			const data=new Uint8Array(await r.arrayBuffer());if(controller.signal.aborted||data.length!==size){data.fill(0);throw Error('Invalid response');}return data;
		}finally{clearTimeout(timer);pending=null;body.fill(0);}
	}
	request.abort=()=>{if(pending)pending.abort();};return request;
}
// 台帳を閉じるまで所有者操作と他の機能画面を停止する。
function mountInventoryPanel(root,csrf,onClose,openActions=null){
	const doc=root.ownerDocument,close=doc.createElement('button'),content=doc.createElement('div');close.type='button';close.textContent='所有者画面に戻る';let active=true;
	const client=createInventoryManager(createInventoryHttpRequest(csrf),RecoveryBackup.decodeInventory);
	const actions=doc.createElement('button');actions.type='button';actions.textContent='本体のパスキーを台帳に取り込む・再照合する';
	const setBusy=busy=>{close.disabled=actions.disabled=busy;};
	let manager=mountInventoryManager(content,client,renderRecoveryInventory,setBusy);
	root.replaceChildren(close,content);close.onclick=()=>{if(active&&!close.disabled)onClose();};
	if(typeof openActions==='function'){
		root.insertBefore(actions,content);
		actions.onclick=()=>{
			if(!active||actions.disabled||!root.contains(actions)){return;}
			manager.clear();actions.remove();manager=openActions(content,csrf,setBusy);
		};
	}
	return {clear(){active=false;manager.clear();root.replaceChildren();}};
}
if(typeof module!=='undefined'&&module.exports){module.exports={createInventoryManager,mountInventoryManager,createInventoryHttpRequest,mountInventoryPanel};}
