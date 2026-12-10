// 本体履歴の読取り専用HTTP通信を構成する。認証と個体の信頼確認は呼出し側が担当する。
function createHistoryHttpRequest(csrf,mode){
	const protocol=globalThis.location?.protocol;
	if(typeof csrf!=='string'||!/^[0-9a-f]{32}$/.test(csrf)||!((mode==='basic'&&protocol==='http:')||(mode==='secure'&&protocol==='https:'&&globalThis.isSecureContext))){throw Error('Invalid Manager context');}
	let pending=null;
	async function request(packet){
		if(pending||!(packet instanceof Uint8Array)||packet.length!==16||packet[0]!==1||packet[1]<20||packet[1]>23||packet[3]){throw Error('Invalid history request');}
		if(packet[1]===23&&(!new DataView(packet.buffer,packet.byteOffset,packet.byteLength).getUint32(4,true)||packet.slice(8).some(Boolean))){throw Error('Invalid capacity request');}
		const controller=new AbortController();pending=controller;
		const timer=setTimeout(()=>controller.abort(),5000);
		let response=null,reader=null;
		try{
			response=await fetch('/api/v1/history-diagnostic',{method:'POST',headers:{'Content-Type':'application/octet-stream','X-KeyCore-CSRF':csrf},body:packet,credentials:'same-origin',mode:'same-origin',cache:'no-store',redirect:'error',referrerPolicy:'same-origin',signal:controller.signal});
			if(controller.signal.aborted){throw Error('History unavailable');}
			if(packet[1]!==20&&response.status===409){throw new HistoryRevisionChanged();}
			if(response.status!==200||response.headers.get('Content-Type')!=='application/octet-stream'||response.headers.get('Content-Length')!=='16'){throw Error('History unavailable');}
			if(!response.body){throw Error('Missing history body');}
			// 診断応答は常に16B。宣言長だけを信頼せず、本文を固定長で受け取る。
			const data=new Uint8Array(16);let offset=0;reader=response.body.getReader();
			for(;;){
				const {value,done}=await reader.read();
				if(controller.signal.aborted){throw Error('History unavailable');}
				if(done){break;}
				if(!(value instanceof Uint8Array)||value.length>data.length-offset){throw Error('Invalid history response');}
				data.set(value,offset);offset+=value.length;
			}
			if(offset!==data.length){throw Error('Invalid history response');}
			return data;
		}catch(error){
			if(reader){reader.cancel().catch(()=>{});}else if(response?.body){response.body.cancel().catch(()=>{});}
			throw error;
		}finally{if(reader){reader.releaseLock();}clearTimeout(timer);pending=null;}
	}
	request.abort=()=>{if(pending){pending.abort();}};
	return request;
}
class HistoryRevisionChanged extends Error{}

// 既存op20/21/22の確定状態を照合し、途中の一覧や失効した一覧を返さない。
function createHistoryManager(request){
	if(typeof request!=='function'){throw Error('Invalid history transport');}
	let epoch=0,sequence=0,busy=false;
	const decoder=new TextDecoder('utf-8',{fatal:true,ignoreBOM:true});
	function current(e){if(e!==epoch){throw Error('Stale history session');}}
	async function exchange(e,op,revision=0,index=0,part=0){
		current(e);const packet=new Uint8Array(16),v=new DataView(packet.buffer);
		packet.set([1,op,++sequence&255]);v.setUint32(4,revision,true);packet[8]=index;packet[9]=part;
		const r=await request(packet);current(e);
		if(!(r instanceof Uint8Array)||r.length!==16||r[0]!==1||r[1]!==op||r[2]!==packet[2]||r[3]){throw Error('Invalid history response');}
		return r;
	}
	async function info(e){
		const r=await exchange(e,20),v=new DataView(r.buffer,r.byteOffset,r.byteLength);
		const [source,history,profiles,historyCount,profileCount,ready,max,kib]=r.slice(4,12),revision=v.getUint32(12,true);
		if(source>6||ready>1||max!==10||kib!==48||(source===0&&ready)){throw Error('Invalid history geometry');}
		if(source!==0&&(!profiles||history+profiles>max||historyCount>history||profileCount>profiles||(source===1&&(revision||historyCount||profileCount))||((source===2||source===6)&&(revision!==1||historyCount||profileCount!==1))||([3,4,5].includes(source)&&(!revision||!profileCount)))){throw Error('Invalid history state');}
		return {raw:r.slice(),value:Object.freeze(ready?{source,history,profiles,historyCount,profileCount,ready:true,max,kib,revision}:{source,ready:false,max,kib})};
	}
	async function refresh(){
		if(busy){throw Error('History read in progress');}
		busy=true;const e=epoch;
		try{
			const {raw,value}=await info(e),entries=[],ids=new Set();let capacity=null;
			if(value.ready){
				for(let i=0;i<value.historyCount+value.profileCount;i++){
					const r=await exchange(e,21,value.revision,i),v=new DataView(r.buffer,r.byteOffset,r.byteLength),id=v.getUint32(10,true),flags=r[14],length=r[15];
					if(v.getUint32(4,true)!==value.revision){throw new HistoryRevisionChanged();}
					if(r[8]!==i||r[9]||!id||ids.has(id)||flags>15||length>32||((flags&2)&&!(flags&1))){throw Error('Invalid history entry');}
					const bytes=new Uint8Array(32);
					for(let part=0;part<4;part++){
						const n=await exchange(e,22,value.revision,i,part);
						if(new DataView(n.buffer,n.byteOffset,n.byteLength).getUint32(4,true)!==value.revision){throw new HistoryRevisionChanged();}
						bytes.set(n.slice(8),part*8);
					}
					if(bytes.slice(length).some(Boolean)){throw Error('Invalid history name padding');}
					const name=decoder.decode(bytes.slice(0,length));
					if(/[\u0000-\u001f\u007f-\u009f]/u.test(name)){throw Error('Invalid history name');}
					ids.add(id);entries.push(Object.freeze({id,flags,name}));
				}
				if(entries.filter(x=>x.flags&1).length!==value.profileCount||entries.filter(x=>x.flags&2).length!==(value.profileCount?1:0)){throw Error('Invalid history counts');}
				if(value.source===5){const r=await exchange(e,23,value.revision),v=new DataView(r.buffer,r.byteOffset,r.byteLength),used=v.getUint32(8,true),total=v.getUint32(12,true);if(v.getUint32(4,true)!==value.revision||total!==20192||used<32||used>total){throw Error('Invalid history capacity');}capacity=Object.freeze({used,total});}
				const after=await info(e);
				if(!raw.slice(4).every((b,i)=>b===after.raw[i+4])){throw new HistoryRevisionChanged();}
			}
			current(e);return Object.freeze({diagnostic:value,entries:Object.freeze(entries),...(capacity?{capacity}:{})});
		}finally{busy=false;}
	}
	return {refresh,invalidate(){++epoch;if(typeof request.abort==='function'){request.abort();}}};
}
// 履歴情報をテキストとして表示する。保存・編集・認証操作は提供しない。
function mountHistoryManager(root,client){
	if(!root||typeof client?.refresh!=='function'||typeof client?.invalidate!=='function'){throw Error('Invalid history UI');}
	const doc=root.ownerDocument,el=(tag,text='')=>{const e=doc.createElement(tag);e.textContent=text;return e;};
	const section=el('section'),refresh=el('button','履歴を読み込む'),status=el('p','未取得'),list=el('ul');
	refresh.type='button';status.setAttribute('role','status');
	let active=true,busy=false;
	refresh.onclick=async()=>{
		if(!active||busy){return;}
		busy=true;refresh.disabled=true;list.replaceChildren();status.textContent='読み込み中。';
		try{
			const result=await client.refresh();if(!active){return;}
			const h=result.diagnostic;
			if(!h.ready){status.textContent='確定状態を取得できません。';return;}
			const align=(n,a)=>Math.ceil(n/a)*a;
			const requiredKiB=(2*align(align(32+2016*(h.history+h.profiles)+12,256)+256,4096)+8192)/1024;
			status.textContent='改訂 '+h.revision+' / 履歴 '+h.historyCount+'/'+h.history+' / プロファイル '+h.profileCount+'/'+h.profiles+' / 固定予約 '+h.kib+'KiB'+(result.capacity?' / 有効データ '+result.capacity.used+' / '+result.capacity.total+' B':' / 現在の上限での最小必要容量 '+requiredKiB+'KiB / 固定予約との差 '+(h.kib-requiredKiB)+'KiB');
			for(const row of result.entries){list.append(el('li',((row.flags&1)?'プロファイル':'履歴')+' #'+row.id+' '+(row.name||'（名称なし）')+((row.flags&2)?' [現用]':'')+((row.flags&4)?' [保護]':'')+((row.flags&8)?' [復帰必須]':'')));}
		}catch(error){
			if(active){
				list.replaceChildren();
				status.textContent=error instanceof HistoryRevisionChanged
					?'確定履歴が更新されました。履歴を読み込み直してください。'
					:'取得に失敗しました。再接続または再認証してください。';
			}
		}
		finally{busy=false;if(active){refresh.disabled=false;}}
	};
	section.append(el('h2','本体履歴・プロファイル'),refresh,status,list);root.replaceChildren(section);
	return {clear(){active=false;refresh.disabled=true;list.replaceChildren();status.textContent='';client.invalidate();root.replaceChildren();}};
}
if(typeof module!=='undefined'&&module.exports){module.exports={createHistoryHttpRequest,createHistoryManager,mountHistoryManager};}
