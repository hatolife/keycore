// 個体認証済みHTTPSのManager画面だけで構築する。外部通信・リダイレクト・再送を禁止する。
function createPasskeyHttpRequest(csrf,ownerAuth=false){
	if(globalThis.location?.protocol!=='https:'||!globalThis.isSecureContext||typeof csrf!=='string'||!/^[0-9a-f]{32}$/.test(csrf)){throw Error('Secure Manager required');}
	const paths=new Set(['cm-authenticate','open','read','delete-prepare','delete-auth-begin','delete-commit','delete-cancel'].map(x=>'/api/v1/passkeys-'+x));
	let pending=null;
	async function request(path,body){
		const reauth=ownerAuth&&path==='/api/v1/owner-authenticate';
		if(pending||!(body instanceof Uint8Array)||(reauth?(body.length<5||body.length>132):(!paths.has(path)||body.length>63))){throw Error('Invalid request');}
		const controller=new AbortController();pending=controller;
		const timer=setTimeout(()=>controller.abort(),5000);
		try{
			const transfer=fetch(path,{method:'POST',headers:{'Content-Type':'application/octet-stream','X-KeyCore-CSRF':csrf},body,credentials:'same-origin',mode:'same-origin',cache:'no-store',redirect:'error',referrerPolicy:'same-origin',signal:controller.signal});
			// Fetch が BufferSource を取り込んだ直後に画面所有の平文を捨てる。
			if(reauth||path==='/api/v1/passkeys-cm-authenticate'){body.fill(0);}
			const response=await transfer;
			if(controller.signal.aborted||response.status!==200||response.headers.get('Content-Type')!=='application/octet-stream'){throw Error('Unavailable');}
			const length=response.headers.get('Content-Length');
			if(!length||!/^(0|[1-9][0-9]{0,3})$/.test(length)||Number(length)>1032){throw Error('Invalid response');}
			const data=new Uint8Array(await response.arrayBuffer());
			if(controller.signal.aborted||data.length!==Number(length)){data.fill(0);throw Error('Invalid response');}
			return data;
		}finally{clearTimeout(timer);pending=null;}
	}
	request.abort=()=>{if(pending){pending.abort();}};
	return request;
}
// Secureの認証済み通信層へ接続する。認証情報の保存は行わない。
function createPasskeyManager(request, reauthenticate, approvePhysical){
	if([request,reauthenticate,approvePhysical].some(x=>typeof x!=='function')){throw Error('Invalid passkey manager configuration');}
	const prefix='/api/v1/passkeys-',fields=['rp','service','account','name'],decoder=new TextDecoder('utf-8',{fatal:true,ignoreBOM:true});
	let epoch=0,busy=false,snapshot=null,pendingPin=null;
	function current(e){if(e!==epoch){throw Error('Stale session');}}
	function frame(id,index=null,confirm=false){
		if(typeof id!=='bigint'||id<=0n||id>0xffffffffffffffffn){throw Error('Invalid view or target');}
		const b=new Uint8Array(index===null?8:confirm?13:12),v=new DataView(b.buffer);
		v.setBigUint64(0,id,true);
		if(index!==null){if(!Number.isInteger(index)||index<0||index>=1024){throw Error('Invalid index');}v.setUint32(8,index,true);}
		if(confirm){b[12]=1;}
		return b;
	}
	async function send(e,path,body,min,max=min){
		current(e);
		let b;
		try{
			b=await request(prefix+path,body);
			current(e);
			if(!(b instanceof Uint8Array)||b.length<min||b.length>max){throw Error('Invalid response');}
			return b;
		}catch(error){if(b instanceof Uint8Array)b.fill(0);throw error;}
		finally{body.fill(0);}
	}
	async function readValue(e,path,body,min,max,decode){
		const b=await send(e,path,body,min,max);
		try{current(e);return decode(b);}finally{b.fill(0);}
	}
	function number(b){return new DataView(b.buffer,b.byteOffset,b.byteLength);}
	function row(b,index){
		const v=number(b),result={index};let at=0;
		for(const key of fields){
			if(at+2>b.length){throw Error('Invalid row');}
			const len=v.getUint16(at,true);at+=2;
			if(len>256||(key==='rp'&&(!len||len>253))||at+len>b.length){throw Error('Invalid row');}
			const value=decoder.decode(b.subarray(at,at+len));at+=len;
			if(/[\u0000-\u001f\u007f]/.test(value)){throw Error('Invalid row');}
			result[key]=value;
		}
		if(at!==b.length){throw Error('Invalid row');}
		return Object.freeze(result);
	}
	async function load(e){
		const [view,existing,remaining]=await readValue(e,'open',new Uint8Array(0),16,16,data=>{
			const b=number(data);
			return [b.getBigUint64(0,true),b.getUint32(8,true),b.getUint32(12,true)];
		});
		if(!view||existing>1024){throw Error('Invalid catalog');}
		const rows=[];
		for(let i=0;i<existing;i++){rows.push(await readValue(e,'read',frame(view,i),8,1032,b=>row(b,i)));}
		current(e);snapshot=Object.freeze({view,existing,remaining,rows:Object.freeze(rows)});return snapshot;
	}
	async function refresh(){
		if(busy){return null;}
		busy=true;snapshot=null;const e=epoch;
		try{return await load(e);}
		catch(_){return null;}
		finally{busy=false;}
	}
	function invalidate(){++epoch;snapshot=null;if(pendingPin){pendingPin.fill(0);pendingPin=null;}if(typeof request.abort==='function'){request.abort();}}
	async function authenticate(pin){
		if(busy||typeof pin!=='string'){return false;}
		const bytes=new TextEncoder().encode(pin);
		try{
			if(!bytes.length||bytes.length>63||pin.includes('\0')||decoder.decode(bytes)!==pin){return false;}
			pin='';busy=true;snapshot=null;pendingPin=bytes;const e=++epoch;
			try{await send(e,'cm-authenticate',bytes,0);return true;}
			catch(_){return false;}
			finally{busy=false;}
		}finally{bytes.fill(0);if(pendingPin===bytes){pendingPin=null;}}
	}
	async function remove(selected,confirmed){
		if(busy||confirmed!==true||!snapshot||!snapshot.rows.includes(selected)){return {status:'denied',catalog:null};}
		busy=true;const e=epoch,view=snapshot.view;snapshot=null;
		let target=0n,dispatched=false;
		try{
			const fresh=await readValue(e,'read',frame(view,selected.index),8,1032,b=>row(b,selected.index));
			if(fields.some(key=>fresh[key]!==selected[key])){throw Error('Selection changed');}
			target=await readValue(e,'delete-prepare',frame(view,selected.index,true),8,8,b=>number(b).getBigUint64(0,true));
			if(!target){throw Error('Invalid target');}
			const attempt=await readValue(e,'delete-auth-begin',frame(target),4,4,b=>number(b).getUint32(0,true));
			current(e);
			if(!attempt||await reauthenticate(attempt,target)!==true){throw Error('Reauthentication required');}
			current(e);
			if(await approvePhysical(target)!==true){throw Error('Physical approval required');}
			current(e);
			// 承認コールバックはUIの進行確認に過ぎず、実際の承認は本体が強制する。
			dispatched=true;
			await send(e,'delete-commit',frame(target),0);
			// 削除成功後の一覧取得失敗は削除自体の失敗とは区別する。
			try{return {status:'deleted',catalog:await load(e)};}
			catch(_){return {status:'deleted',catalog:null};}
		}catch(_){
			if(dispatched){return {status:'unknown',catalog:null};}
			if(target&&e===epoch){try{await send(e,'delete-cancel',frame(target),0);}catch(_){}}
			return {status:'denied',catalog:null};
		}finally{busy=false;}
	}
	return {refresh,remove,invalidate,authenticate};
}
// Secure認証済み画面専用。ログアウト・切断・画面終了時は上位層からclearを呼ぶ。
function mountPasskeyManager(root,client,onBusy=()=>{}){
	const doc=root.ownerDocument;
	const el=(tag,value='')=>{const node=doc.createElement(tag);node.textContent=value;return node;};
	const button=(value)=>{const b=el('button',value);b.type='button';return b;};
	const section=el('section'),refresh=button('一覧を取得'),status=el('p','未取得'),search=el('input'),filter=el('select'),table=el('table'),details=el('div');
	search.type='search';search.setAttribute('aria-label','パスキー検索');filter.setAttribute('aria-label','RP IDで絞り込み');status.setAttribute('role','status');
	let catalog=null,selected=null,active=true,busy=false;
	const pin=el('input'),authenticate=button('CTAP PINで認証');
	const hasCm=typeof client.authenticate==='function';let cmReady=!hasCm,cmTimer=null,cmGeneration=0;
	function stopCmTimer(){if(cmTimer!==null){clearTimeout(cmTimer);cmTimer=null;}}
	function expireCm(){stopCmTimer();++cmGeneration;cmReady=false;pin.value='';client.invalidate();reset();controls();status.textContent='CTAP認証の期限切れ。削除中だった場合は結果不明です。再認証して一覧を取得してください。';}
	pin.type='password';pin.autocomplete='off';pin.setAttribute('aria-label','CTAP PIN');pin.maxLength=63;
	function controls(){refresh.disabled=busy||!cmReady;pin.disabled=authenticate.disabled=busy;onBusy(busy);}
	authenticate.onclick=async()=>{
		if(!active||busy||!hasCm){return;}
		busy=true;cmReady=false;stopCmTimer();++cmGeneration;reset();controls();status.textContent='CTAP認証中';
		try{
			const pending=client.authenticate(pin.value);pin.value='';
			const ok=await pending;if(!active){return;}
			cmReady=ok===true;if(cmReady){cmTimer=setTimeout(expireCm,115000);}status.textContent=cmReady?'CTAP認証済み。一覧を取得できます。':'CTAP認証に失敗しました。PINと試行制限を確認してください。';
		}catch(_){if(active){status.textContent='CTAP認証に失敗しました。';}}
		finally{pin.value='';busy=false;if(active){controls();}}
	};
	function reset(){
		catalog=null;selected=null;search.value='';filter.replaceChildren();table.replaceChildren();details.replaceChildren();search.disabled=filter.disabled=true;
	}
	function draw(){
		if(!active||!catalog){return;}
		selected=null;details.replaceChildren();table.replaceChildren();
		const head=table.createTHead().insertRow();
		for(const label of ['RP ID','サービス','アカウント','表示名','操作']){head.append(el('th',label));}
		const body=table.createTBody(),query=search.value.toLowerCase();
		for(const row of catalog.rows){
			if(filter.value&&row.rp!==filter.value){continue;}
			if(![row.rp,row.service,row.account,row.name].some(x=>x.toLowerCase().includes(query))){continue;}
			const tr=body.insertRow();
			for(const value of [row.rp,row.service,row.account,row.name]){const cell=el('td');const text=el('bdi',value||'—');cell.append(text);tr.append(cell);}
			const choose=button('削除対象に選択');choose.disabled=busy;
			tr.insertCell().append(choose);
			choose.onclick=()=>{if(active&&!busy&&root.contains(choose)){select(row);}};
		}
	}
	function setCatalog(value){
		reset();catalog=value;
		if(!catalog){return;}
		const all=el('option','すべてのRP ID');all.value='';filter.append(all);
		for(const rp of [...new Set(catalog.rows.map(row=>row.rp))].sort()){const option=el('option',rp);option.value=rp;filter.append(option);}
		search.disabled=filter.disabled=false;draw();
	}
	function select(row){
		selected=row;details.replaceChildren();
		details.append(el('p','削除対象'));
		for(const [label,value] of [['RP ID',row.rp],['サービス',row.service],['アカウント',row.account],['表示名',row.name]]){const line=el('p',label+': ');line.append(el('bdi',value||'—'));details.append(line);}
		details.append(el('p','削除は復元できません。登録先サービス側の登録情報は削除されません。代替のログイン・復旧手段を確認してください。所有者の再認証と本体の新規物理承認が必要です。'));
		const label=el('label'),check=el('input'),go=button('この1件を削除'),cancel=button('取消');check.type='checkbox';go.disabled=true;
		label.append(check,doc.createTextNode(' 上記の1件を削除することを確認しました'));
		details.append(label,go,cancel);
		check.onchange=()=>{go.disabled=!check.checked;};
		cancel.onclick=()=>{if(active&&!busy){selected=null;details.replaceChildren();}};
		go.onclick=async()=>{
			if(!active||busy||selected!==row||!check.checked||!root.contains(go)){return;}
			busy=true;const cm=cmGeneration;controls();reset();status.textContent='再認証・物理承認後に削除します。';
			try{
				const result=await client.remove(row,true);
				if(!active||cm!==cmGeneration){return;}
				setCatalog(result.catalog);if(!result.catalog&&hasCm){cmReady=false;stopCmTimer();}
				if(result.status==='deleted'){status.textContent=result.catalog?'削除完了。 '+summary(result.catalog):'削除完了。必要に応じてCTAP再認証し、一覧を手動で再取得してください。';}
				else if(result.status==='unknown'){status.textContent='削除結果不明。再送せずCTAP再認証し、一覧を手動で再取得してください。';}
				else{status.textContent='削除は確認できませんでした。一覧を再取得してください。';}
			}catch(_){if(active&&cm===cmGeneration){status.textContent='結果不明。再送せず一覧を手動で再取得してください。';}}
			finally{busy=false;if(active){controls();draw();}}
		};
	}
	function summary(value){return '登録済み '+value.existing+' 件 / 空き '+value.remaining+' 件';}
	refresh.onclick=async()=>{
		if(!active||busy||!cmReady){return;}
		busy=true;const cm=cmGeneration;controls();reset();status.textContent='取得中';
		try{
			const value=await client.refresh();
			if(!active||cm!==cmGeneration){return;}
			setCatalog(value);if(!value&&hasCm){cmReady=false;stopCmTimer();}status.textContent=value?summary(value):'取得できませんでした。再認証または再接続してください。';
		}catch(_){if(active&&cm===cmGeneration){if(hasCm){cmReady=false;stopCmTimer();}status.textContent='取得できませんでした。';}}
		finally{busy=false;if(active){controls();draw();}}
	};
	search.oninput=filter.onchange=()=>{if(active&&!busy){draw();}};
	section.append(el('h2','パスキー管理'),el('p','このKeyCore本体のdiscoverable credentialだけが対象です。他の認証器、クラウド、非discoverable credentialは一覧化されません。'));if(hasCm){section.append(el('p','Managerの所有者認証とは別にCTAP PIN認証が必要です。'),pin,authenticate);}section.append(refresh,status,search,filter,table,details);root.replaceChildren(section);reset();controls();
	return {clear(){active=false;stopCmTimer();++cmGeneration;pin.value='';client.invalidate();reset();root.replaceChildren();}};
}
// 所有者画面から明示的に選択する。閉じるまで他の所有者操作と同時実行しない。
function mountPasskeyPanel(root,csrf,onClose){
	const doc=root.ownerDocument,el=(tag,text='')=>{const x=doc.createElement(tag);x.textContent=text;return x;};
	const close=el('button','所有者画面に戻る'),prompt=el('section'),content=el('div');close.type='button';
	const request=createPasskeyHttpRequest(csrf,true);let active=true,answer=null,timer=null;
	function stopPrompt(){if(answer)answer(false);}
	function ask(secret){
		if(!active||answer)return Promise.resolve(false);
		return new Promise(resolve=>{
			const input=el('input'),ok=el('button',secret?'再認証する':'本体の物理承認を行った');const cancel=el('button','取消');ok.type=cancel.type='button';input.type='password';input.autocomplete='off';input.maxLength=128;
			prompt.replaceChildren(el('p',secret?'削除対象に対する所有者パスフレーズを再入力してください。':'本体で新しい物理承認を行ってから確定してください。'),...(secret?[input]:[]),ok,cancel);
			answer=value=>{if(!answer)return;answer=null;clearTimeout(timer);timer=null;const bytes=secret&&value?new TextEncoder().encode(input.value):value;input.value='';prompt.replaceChildren();resolve(bytes);};
			ok.onclick=()=>{if(active&&answer)answer(true);};cancel.onclick=stopPrompt;timer=setTimeout(stopPrompt,30000);
		});
	}
	async function reauth(attempt){
		const secret=await ask(true);if(!(secret instanceof Uint8Array))return false;
		try{if(!active||secret.length<8||secret.length>128)return false;const body=new Uint8Array(4+secret.length);new DataView(body.buffer).setUint32(0,attempt,true);body.set(secret,4);secret.fill(0);
			try{const response=await request('/api/v1/owner-authenticate',body);return active&&response.length===0;}finally{body.fill(0);}
		}finally{secret.fill(0);}
	}
	const client=createPasskeyManager(request,reauth,()=>ask(false)),manager=mountPasskeyManager(content,client,busy=>{close.disabled=busy;});
	root.replaceChildren(close,prompt,content);close.onclick=()=>{if(active&&!close.disabled)onClose();};
	return {clear(){active=false;stopPrompt();manager.clear();root.replaceChildren();}};
}
if(typeof module!=='undefined'&&module.exports){module.exports={createPasskeyHttpRequest,createPasskeyManager,mountPasskeyManager,mountPasskeyPanel};}
