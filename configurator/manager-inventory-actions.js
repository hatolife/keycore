// Secureの全機能評価画面専用。CTAP PIN と所有者の再認証は別。通信結果を自動再送しない。
function mountInventoryActions(root,csrf,setBusy){
	const doc=root.ownerDocument,make=(tag,text='')=>{const node=doc.createElement(tag);node.textContent=text;return node;};
	const button=text=>{const b=make('button',text);b.type='button';return b;};
	const field=name=>{const x=make('input');x.type='password';x.autocomplete='off';x.setAttribute('aria-label',name);return x;};
	const section=make('section'),pin=field('台帳取得用CTAP PIN'),load=button('認証して本体と台帳を取得'),status=make('p'),rows=make('div'),form=make('div');
	const request=createInventoryHttpRequest(csrf,true),cm=createPasskeyHttpRequest(csrf,true);
	const inventory=createInventoryManager(request,RecoveryBackup.decodeInventory);
	const catalog=createPasskeyManager(cm,()=>false,()=>false);
	const encoder=new TextEncoder();
	let active=true,busy=false,epoch=0,timer=null,answer=null,committing=false;
	status.setAttribute('role','status');pin.maxLength=63;
	section.append(make('h2','本体のパスキーと台帳の照合'),make('p','この認証器の検出可能なパスキーだけが対象です。秘密鍵は取り込まず、登録先の認証情報も変更しません。'),pin,load,status,rows,form);
	root.replaceChildren(section);
	function current(e){if(!active||epoch!==e)throw Error('Expired');}
	function lock(value){busy=value;pin.disabled=load.disabled=value;setBusy(value);}
	function reset(){
		++epoch;clearTimeout(timer);pin.value='';rows.replaceChildren();
		if(answer)answer(false);
		form.replaceChildren();catalog.invalidate();inventory.invalidate();
	}
	function expire(){
		if(!active)return;
		reset();status.textContent=committing?'更新結果不明。再送せずに再取得してください。':'操作期限切れ。もう一度認証してください。';
	}
	function ask(password){
		return new Promise(resolve=>{
			const secret=field('台帳操作の所有者パスフレーズ'),ok=button(password?'所有者として再認証':'本体で承認したので確定'),cancel=button('操作を取り消す');
			if(password){secret.maxLength=128;form.append(secret);}
			else{form.append(make('p','本体でこの操作を物理承認してください。画面のボタンだけでは保存できません。'));}
			form.append(ok,cancel);
			const finish=value=>{if(answer!==finish)return;answer=null;secret.value='';form.replaceChildren();resolve(value);};
			answer=finish;
			cancel.onclick=()=>finish(false);
			ok.onclick=()=>{if(!password||secret.value)finish(password?encoder.encode(secret.value):true);};
			(password?secret:cancel).focus();
		});
	}
	// 取得時の一覧世代と行を再読し、表示した全欄の一致を確認する。本体でもCMの内部IDに拘束する。
	async function reselect(e,view,row){
		const body=new Uint8Array(12),v=new DataView(body.buffer);v.setBigUint64(0,view,true);v.setUint32(8,row.index,true);
		let reply;
		try{
			reply=await cm('/api/v1/passkeys-read',body);current(e);
			const data=new DataView(reply.buffer,reply.byteOffset,reply.byteLength),decoder=new TextDecoder('utf-8',{fatal:true,ignoreBOM:true});
			let at=0;
			for(const field of ['rp','service','account','name']){
				const n=data.getUint16(at,true);at+=2;
				if(n>256||at+n>reply.length||decoder.decode(reply.subarray(at,at+n))!==row[field])throw Error('Changed');
				at+=n;
			}
			if(at!==reply.length)throw Error('Invalid row');
		}finally{body.fill(0);if(reply)reply.fill(0);}
	}
	async function operate(e,inv,cmView,row,adding,title){
		let token,attempt,secret,auth,bytes,sent=false;
		lock(true);rows.replaceChildren(title);form.replaceChildren();status.textContent='操作対象の再確認中';
		try{
			if(adding)await reselect(e,cmView.view,row);
			current(e);
			bytes=new Uint8Array(adding?17:37);const v=new DataView(bytes.buffer);
			v.setUint32(0,inv.generation,true);
			if(adding){v.setBigUint64(4,cmView.view,true);v.setUint32(12,row.index,true);}
			else{bytes.set(encoder.encode(row.id),4);}
			bytes[bytes.length-1]=1;
			token=await request(adding?'/api/v1/inventory-import-prepare':'/api/v1/inventory-recheck-prepare',bytes);current(e);
			if(!token.some(Boolean))throw Error('No target');
			attempt=await request('/api/v1/inventory-action-auth-begin',token.slice());current(e);
			if(!attempt.some(Boolean))throw Error('No challenge');
			status.textContent='この1件について再認証してください。';
			secret=await ask(true);current(e);
			if(!secret||secret.length<8||secret.length>128)throw Error('Canceled');
			auth=new Uint8Array(4+secret.length);auth.set(attempt);auth.set(secret,4);secret.fill(0);
			const response=await cm('/api/v1/owner-authenticate',auth);
			if(response.length){response.fill(0);throw Error('Denied');}current(e);
			if(await ask(false)!==true)throw Error('Canceled');
			current(e);sent=committing=true;status.textContent='台帳に保存中';
			await request('/api/v1/inventory-action-commit',token.slice());current(e);
			status.textContent=adding?'台帳に1件取り込みました。再取得して確認してください。':'台帳の状態を1件更新しました。再取得して確認してください。';
		}catch(_){
			if(!sent&&active&&e===epoch&&token){try{await request('/api/v1/inventory-action-cancel',token.slice());}catch(_){}}
			if(active&&e===epoch)status.textContent=sent?'更新結果不明。再送せずに再取得してください。':'操作を中止しました。再取得してください。';
		}finally{
			for(const data of [token,attempt,secret,auth,bytes])if(data)data.fill(0);
			committing=false;if(active){reset();lock(false);}
		}
	}
	function display(e,inv,cmView){
		function line(row,adding,position){
			const p=make('p'),choose=button(adding?'取込対象に選択':'再照合対象に選択');
			const label=()=>[adding?row.rp:row.rp_id,row.service,row.account,adding?row.name:row.display_label].map(x=>make('bdi',x||'—'));
			const describe=node=>{node.append(make('bdi',String(position+1)+'. '));for(const part of label())node.append(part,doc.createTextNode(' / '));};
			describe(p);
			if(!adding)p.append(make('span',row.presence==='present'?'取得時に存在':'不明'));
			p.append(choose);rows.append(p);
			choose.onclick=()=>{
				if(!active||busy||epoch!==e||!rows.contains(choose))return;
				const title=make('p',adding?'取込対象：':'再照合対象：');describe(title);
				const label=make('label'),check=make('input'),go=button(adding?'台帳に取り込む':'本体と再照合する');
				check.type='checkbox';go.disabled=true;label.append(check,doc.createTextNode(' 上記の1件を確認しました'));
				check.onchange=()=>{go.disabled=!check.checked;};
				const warning=make('p',adding?'この公開情報を台帳に追加します。':'本体から見つからない場合は不明に変更します。サービス側の削除とは見なしません。');
				form.replaceChildren(title,warning,label,go);
				go.onclick=()=>{if(active&&!busy&&epoch===e&&check.checked&&form.contains(go))operate(e,inv,cmView,row,adding,title);};
			};
		}
		rows.append(make('h3','本体のパスキー'));
		for(const row of cmView.rows)line(row,true,row.index);
		rows.append(make('h3','台帳から再照合'));
		for(const [index,item] of inv.inventory.items.entries()){
			if(item.kind==='fido2-discoverable'&&item.source==='device'&&['present','unknown'].includes(item.presence))line(item,false,index);
		}
	}
	load.onclick=async()=>{
		if(!active||busy||!pin.value)return;
		let value=pin.value;reset();lock(true);const e=epoch;status.textContent='認証中';
		try{
			const auth=catalog.authenticate(value);value='';
			if(!await auth)throw Error('No grant');
			current(e);timer=setTimeout(expire,115000);
			const cmView=await catalog.refresh();current(e);
			const inv=await inventory.refresh();current(e);
			if(!inv||!cmView)throw Error('No view');
			display(e,inv,cmView);status.textContent='本体と台帳を取得しました。';
		}catch(_){if(active&&e===epoch){reset();status.textContent='取得できませんでした。保存庫の解除、CTAP PINと試行制限を確認してください。';}}
		finally{value='';if(active)lock(false);}
	};
	function clear(){active=false;reset();root.replaceChildren();doc.defaultView?.removeEventListener('pagehide',clear);}
	doc.defaultView?.addEventListener('pagehide',clear);
	return {clear};
}
