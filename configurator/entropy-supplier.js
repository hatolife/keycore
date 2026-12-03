// Managerの接続済みセッション専用。外部送信や乱数値の表示・保存は行わない。
function createEntropySupplier(csrf, intervalMs=60000){
	if(typeof csrf!=='string'||! /^[0-9a-f]{32}$/.test(csrf)||!Number.isInteger(intervalMs)||intervalMs<1000||intervalMs>3600000){throw Error('Invalid entropy supplier configuration');}
	let active=false,timer=null,pending=null,last=null;
	async function supply(){
		if(!active||pending||!globalThis.crypto||typeof globalThis.crypto.getRandomValues!=='function'){return false;}
		const now=performance.now();
		if(last!==null&&now-last<1000){return false;}
		last=now;
		const bytes=new Uint8Array(64),controller=new AbortController();
		pending=controller;
		let deadline=null;
		try{
			globalThis.crypto.getRandomValues(bytes);
			// 応答のない接続が以後の補強要求を占有し続けないようにする。
			deadline=setTimeout(()=>controller.abort(),10000);
			const response=await fetch('/api/v1/entropy-supplement',{method:'POST',headers:{'Content-Type':'application/octet-stream','X-KeyCore-CSRF':csrf},body:bytes,credentials:'same-origin',mode:'same-origin',redirect:'error',cache:'no-store',referrerPolicy:'no-referrer',signal:controller.signal});
			return active&&!controller.signal.aborted&&response.ok;
		}catch(_){return false;}
		finally{if(deadline!==null){clearTimeout(deadline);}bytes.fill(0);pending=null;}
	}
	function start(){
		if(active){return false;}
		active=true;
		void supply();
		timer=setInterval(()=>{void supply();},intervalMs);
		return true;
	}
	function stop(){
		active=false;
		if(timer!==null){clearInterval(timer);timer=null;}
		if(pending){pending.abort();}
	}
	return {start,stop,supply};
}
if(typeof module!=='undefined'&&module.exports){module.exports={createEntropySupplier};}
