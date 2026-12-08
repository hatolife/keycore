// 所有者ログイン済みのSecure画面から明示的にマウントする。権限と収集期限は本体が判定する。
function mountEntropyCapture(root,csrf){
	const doc=root.ownerDocument,el=(tag,text)=>{const e=doc.createElement(tag);e.textContent=text;return e;};
	const section=el('section',''),status=el('p',''),begin=el('button','物理キー収集を開始'),finish=el('button','補助入力を混合して終了'),cancel=el('button','収集を取消');
	for(const b of [begin,finish,cancel])b.type='button';
	status.setAttribute('role','status');
	const trusted=globalThis.location?.protocol==='https:'&&globalThis.isSecureContext===true&&typeof csrf==='string'&&/^[0-9a-f]{32}$/.test(csrf);
	let state='idle',busy=false,closed=false,controller=null,timer=null,until=0;
	function sync(){begin.disabled=!trusted||closed||busy||state!=='idle';finish.disabled=cancel.disabled=!trusted||closed||busy||state!=='collecting';}
	function stopTimer(){if(timer!==null){clearTimeout(timer);timer=null;}}
	function uncertain(){stopTimer();state='unknown';status.textContent='本体の収集状態を確認できません。自動再送しません。本体の収集期限（最大30秒）を待ち、すべてのキーを離して再接続してください。';sync();}
	function expire(){if(closed||state==='idle'||state==='unknown')return;if(controller)controller.abort();uncertain();}
	async function run(op){
		if(!trusted||closed||busy||(op==='begin'?state!=='idle':state!=='collecting'))return;
		if(op!=='begin'&&performance.now()>=until){expire();return;}
		busy=true;
		if(op==='begin'){
			state='starting';until=performance.now()+30000;timer=setTimeout(expire,30000);
		}
		sync();const c=new AbortController();controller=c;
		const deadline=setTimeout(()=>c.abort(),Math.min(10000,Math.max(0,until-performance.now())));
		try{
			const r=await fetch('/api/v1/entropy-capture-'+op,{method:'POST',headers:{'Content-Type':'application/octet-stream','X-KeyCore-CSRF':csrf},body:new Uint8Array(0),credentials:'same-origin',mode:'same-origin',redirect:'error',cache:'no-store',referrerPolicy:'no-referrer',signal:c.signal});
			if(closed||c.signal.aborted||performance.now()>=until||!r.ok||r.headers.get('Content-Type')!=='application/octet-stream'||r.headers.get('Content-Length')!=='0')throw Error('capture response');
			const data=new Uint8Array(await r.arrayBuffer()),valid=data.length===0;data.fill(0);
			if(closed||c.signal.aborted||performance.now()>=until||!valid)throw Error('capture body');
			if(op==='begin'){state='collecting';status.textContent='収集開始応答を確認しました。開始操作から30秒以内に対象機器の物理キーを不規則に押す・離す操作を行い、終了してください。パスワードは入力しないでください。';}
			else{stopTimer();state='idle';status.textContent=op==='finish'?'混合完了応答を確認しました。保証エントロピーは0です。すべてのキーを離してください。':'取消応答を確認しました。すべてのキーを離してください。';}
		}catch{if(!closed)uncertain();}
		finally{clearTimeout(deadline);controller=null;busy=false;sync();}
	}
	begin.onclick=()=>run('begin');finish.onclick=()=>run('finish');cancel.onclick=()=>run('cancel');
	function clear(){if(closed)return;closed=true;stopTimer();if(controller)controller.abort();globalThis.removeEventListener?.('pagehide',clear);sync();root.replaceChildren();}
	globalThis.addEventListener?.('pagehide',clear);
	section.append(el('h2','物理キーによる乱数補助'),el('p','専用モード中は対象機器の通常キー入力を停止します。押下間隔だけを本体内で混合し、生時刻・キー列は画面へ送信しません。主要乱数源の代替にはなりません。'),begin,finish,cancel,status);
	root.replaceChildren(section);status.textContent=trusted?'すべてのキーを離してから収集を開始してください。':'検証済みHTTPSでのみ利用できます。';sync();return {clear};
}
if(typeof module!=='undefined'&&module.exports){module.exports={mountEntropyCapture};}
