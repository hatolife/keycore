// 可変長KCH v2の実使用量と削除後の範囲、全枠の最大量を区別する。
function historyCompactResizeEstimate(data,h,p,deleted){
	const header=32,min=976,max=3112,used=data.capacity.used,total=data.capacity.total,left=data.entries.length-deleted;
	const low=Math.max(header+left*min,used-deleted*max),high=Math.min(header+left*max,used-deleted*min);
	const before=header+max*(data.diagnostic.history+data.diagnostic.profiles),after=header+max*(h+p);
	return '使用量 '+used+' → '+(low===high?String(low):low+'〜'+high)+' / '+total+' B、全枠最大 '+before+' → '+after+' B'+(after>total?'（満杯前に容量不足の可能性）':'');
}
// 確定履歴だけを操作する。予約の内容・物理承認・Flash書込みは本体が管理する。
function mountHistoryEditor(root,csrf){
	const client=createHistoryManager(createHistoryHttpRequest(csrf,'basic')),doc=root.ownerDocument,el=(tag,text='')=>{const e=doc.createElement(tag);e.textContent=text;return e;};
	const read=el('button','一覧を読込む'),back=el('button','設定編集に戻る'),status=el('p','未取得'),list=el('ul');
	const item=el('select'),action=el('select'),name=el('input'),evict=el('select'),hist=el('input'),profiles=el('input'),remove=el('select'),preview=el('p');
	const reserve=el('button','操作を予約'),commit=el('button','物理承認後に確定'),cancel=el('button','取消'),check=el('button','結果確認');
	name.type='text';name.maxLength=32;remove.multiple=true;remove.size=5;hist.type=profiles.type='number';hist.min='0';profiles.min='1';hist.max=profiles.max='10';
	const kinds=['名称変更','保護切替','プロファイル複製','現用プロファイル切替','履歴から復元','削除','保存数変更','新保存形式へ移行','旧保存形式へ復帰'];
	const option=(value,text)=>{const o=el('option',text);o.value=String(value);return o;};kinds.slice(0,7).forEach((label,i)=>action.append(option(i,label)));
	function label(text,input){const x=el('label',text+' ');x.append(input);return x;}
	let active=true,busy=false,snapshot=null,id=null,pending=false,uncertain=false,controller=null;
	const trialRead=el('button','RAM試験候補を取得'),trialReserve=el('button','RAM操作を予約'),trialCommit=el('button','物理承認後にRAM適用'),trialCancel=el('button','RAM予約を取消'),trialCheck=el('button','RAM状態を確認'),trialDiscard=el('button','試験候補を破棄'),trialRestore=el('button','元の設定への復帰を選択'),trialKeep=el('button','試験設定を維持して編集画面へ'),trialDiff=el('ul');
	let trial=null;
	const align=(n,a)=>Math.ceil(n/a)*a,need=(h,p)=>(2*align(align(32+2016*(h+p)+12,256)+256,4096)+8192)/1024;
	const describe=x=>((x.flags&1)?'プロファイル':'履歴')+' #'+x.id+' '+(x.name||'（名称なし）')+((x.flags&2)?' [現用]':'')+((x.flags&4)?' [保護]':'')+((x.flags&8)?' [復帰必須]':'');
	const removable=x=>!(x.flags&14);
	function clearList(){snapshot=null;list.replaceChildren();item.replaceChildren();evict.replaceChildren();remove.replaceChildren();preview.textContent='';}
	function sync(){const locked=!active||busy||!!id||uncertain||!!trial;read.disabled=locked;back.disabled=!active||busy||!!id||!!(trial&&!trial.unknown);reserve.disabled=locked||!snapshot;commit.disabled=!active||busy||!id||pending||uncertain;cancel.disabled=commit.disabled;check.disabled=!active||busy||!id||(!pending&&!uncertain);for(const x of [item,action,name,evict,hist,profiles,remove]){x.disabled=locked||!snapshot;}
		const idle=active&&!busy&&!id&&!uncertain;trialRead.disabled=!idle||!!trial||!snapshot||![3,5].includes(snapshot.diagnostic.source);trialReserve.disabled=!idle||!trial||!!trial.id||!!trial.unknown||!trial.target||equal(trial.current,trial.target);trialCommit.disabled=!idle||!trial||!trial.id||!!trial.unknown;trialCancel.disabled=trialCommit.disabled;trialCheck.disabled=!idle||!trial||!trial.unknown;trialDiscard.disabled=!idle||!trial||!!trial.id||!!trial.unknown||!equal(trial.current,trial.original);trialRestore.disabled=!idle||!trial||!!trial.id||!!trial.unknown||equal(trial.current,trial.original);trialKeep.disabled=!idle||!trial||!!trial.id||!!trial.unknown||!equal(trial.current,trial.candidate)||equal(trial.current,trial.original);
	}
	async function post(path,body,size){
		const c=new AbortController();controller=c;const timer=setTimeout(()=>c.abort(),5000);
		try{
			const r=await fetch('/api/v1/'+path,{method:'POST',headers:{'Content-Type':'application/octet-stream','X-KeyCore-CSRF':csrf},body,credentials:'same-origin',mode:'same-origin',cache:'no-store',redirect:'error',referrerPolicy:'same-origin',signal:c.signal});
			if(!active||c.signal.aborted||r.status!==200||r.headers.get('Content-Type')!=='application/octet-stream')throw Error('HTTP error');
			const n=configurationResponseSize(r,size),data=new Uint8Array(await r.arrayBuffer());if(!active||c.signal.aborted||data.length!==n)throw Error('Response error');return data;
		}finally{clearTimeout(timer);controller=null;}
	}
	async function run(task,failed){if(!active||busy)return;busy=true;sync();try{await task();}catch(e){if(active)failed(e);}finally{busy=false;sync();}}
	function populate(data){
		clearList();if(!data.diagnostic.ready){status.textContent='確定状態を取得できません。';return;}
		snapshot=data;const h=data.diagnostic;hist.value=String(h.history);profiles.value=String(h.profiles);name.value='';
		status.textContent='改訂 '+h.revision+' / 履歴 '+h.historyCount+'/'+h.history+' / プロファイル '+h.profileCount+'/'+h.profiles+' / 固定予約 '+h.kib+'KiB'+(data.capacity?' / 有効データ '+data.capacity.used+' / '+data.capacity.total+' B / 空き '+(data.capacity.total-data.capacity.used)+' B':' / 必要 '+need(h.history,h.profiles)+'KiB / 差 '+(h.kib-need(h.history,h.profiles))+'KiB');
		action.replaceChildren();if(h.source===4||h.source===6){action.append(option(7,kinds[7]));action.value='7';}else{kinds.slice(0,7).forEach((label,i)=>action.append(option(i,label)));if(h.source===5)action.append(option(8,kinds[8]));action.value='0';}
		evict.append(option(0,'削除なし'));for(const x of data.entries){list.append(el('li',describe(x)));item.append(option(x.id,describe(x)));if(removable(x)){remove.append(option(x.id,describe(x)));if(!(x.flags&1))evict.append(option(x.id,describe(x)));}}
		if(data.entries.length)item.value=String(data.entries[0].id);evict.value='0';update();
	}
	read.onclick=()=>{if(read.disabled)return;return run(async()=>{clearList();status.textContent='読込み中。';const result=await client.refresh();if(active)populate(result);},()=>{clearList();status.textContent='取得失敗。再読込み。';});};
	function packet(){
		if(!snapshot||!snapshot.diagnostic.revision)throw Error('確定設定を先に保存してください。');
		const h=snapshot.diagnostic,k=Number(action.value),x=snapshot.entries.find(e=>e.id===Number(item.value)),body=new Uint8Array(48),v=new DataView(body.buffer);v.setUint32(0,h.revision,true);body[4]=k;
		if(k===7&&(h.source===4||h.source===6))return {body,text:'全履歴を保持して新保存形式へ移行します。物理承認が必要です。'};
		if(k===8&&h.source===5)return {body,text:'全履歴に拡張設定がない場合のみ旧保存形式へ復帰します。物理承認が必要です。'};
		if(![3,5].includes(h.source))throw Error('新保存形式への移行を先に実施してください。');
		if(k===6){
			const a=Number(hist.value),b=Number(profiles.value),ids=Array.from(remove.selectedOptions,o=>Number(o.value));
			if(hist.value===''||profiles.value===''||!Number.isInteger(a)||!Number.isInteger(b)||a<0||b<1||a+b>10||(h.source===3&&need(a,b)>h.kib))throw Error('保存数・容量が不正です。');
			const selected=snapshot.entries.filter(e=>ids.includes(e.id)&&removable(e));if(selected.length!==ids.length||selected.filter(e=>e.flags&1).length!==Math.max(0,h.profileCount-b)||selected.filter(e=>!(e.flags&1)).length!==Math.max(0,h.historyCount-a))throw Error('削除対象：履歴 '+Math.max(0,h.historyCount-a)+'件、プロファイル '+Math.max(0,h.profileCount-b)+'件。'+(h.source===5?'削除対象を選択してください。':'必要 '+need(h.history,h.profiles)+' → '+need(a,b)+'KiB。'));
			body[5]=a;body[6]=b;body[7]=ids.length;ids.forEach((n,i)=>v.setUint32(8+i*4,n,true));return {body,text:'保存数 '+h.history+'/'+h.profiles+' → '+a+'/'+b+(h.source===5?'、'+historyCompactResizeEstimate(snapshot,a,b,ids.length)+'、本体で検査':'、必要 '+need(h.history,h.profiles)+' → '+need(a,b)+'KiB')+'、削除 '+(selected.map(describe).join(' / ')||'なし')};
		}
		if(!x||!Number.isInteger(k)||k<0||k>5)throw Error('対象を選択してください。');v.setUint32(8,x.id,true);let detail=kinds[k]+'：'+describe(x);
		if(k===0||k===2){const bytes=new TextEncoder().encode(name.value);if(bytes.length>32||new TextDecoder('utf-8',{fatal:true,ignoreBOM:true}).decode(bytes)!==name.value||/\p{Cc}/u.test(name.value)||(k===2&&!bytes.length))throw Error('名称はUTF-8で32バイト以内。');body[5]=bytes.length;body.set(bytes,16);detail+=' → '+name.value;}
		if(k===1){body[6]=(x.flags&4)?0:1;detail+=body[6]?' → 保護':' → 解除';}
		if(k===2&&h.profileCount>=h.profiles)throw Error('プロファイル枠が満杯です。');
		if(k===3&&(!(x.flags&1)||(x.flags&2)))throw Error('非現用プロファイルを選択してください。');
		if(k===4){if((x.flags&1)||snapshot.entries.some(e=>(e.flags&2)&&(e.flags&12)))throw Error('復元できない対象です。');const e=Number(evict.value),needed=h.historyCount>=h.history||h.historyCount+h.profileCount>=h.max;if(needed){const y=snapshot.entries.find(e2=>e2.id===e&&e2.id!==x.id&&!(e2.flags&1)&&removable(e2));if(!y)throw Error('削除する別の履歴を選択してください。');v.setUint32(12,e,true);detail+=' / 削除 '+describe(y);}else if(e)throw Error('削除対象は不要です。');}
		if(k===5&&!removable(x))throw Error('現用・保護・復帰必須の項目は削除不可。');
		return {body,text:detail};
	}
	function update(){try{preview.textContent=packet().text;}catch(e){preview.textContent=e.message;}}
	for(const x of [item,action,name,evict,hist,profiles,remove])x.oninput=x.onchange=update;
	reserve.onclick=()=>{if(reserve.disabled)return;let p;try{p=packet();}catch(e){preview.textContent=e.message;return;}return run(async()=>{const target=await post('history-prepare',p.body,8);if(!target.some(Boolean))throw Error('Invalid target');id=target;preview.textContent=p.text;status.textContent='予約済み。30秒以内に新規物理承認し確定。';},()=>{uncertain=true;clearList();status.textContent='予約結果不明。再予約せず、設定編集に戻ってセッションを終了してください。';});};
	function result(code){if(code===1){pending=true;uncertain=false;status.textContent='保存中。結果を確認してください。';return;}id=null;pending=uncertain=false;clearList();status.textContent=code===2?'保存完了。再読込み。':code===3?'変更なし。再読込み。':'未完了・結果不明 ('+code+')。再送せず本体を確認。';}
	function unknown(){uncertain=true;status.textContent='通信失敗。確定を再送せず結果を確認してください。';}
	commit.onclick=()=>{if(commit.disabled)return;return run(async()=>result((await post('history-commit',id,1))[0]),unknown);};
	check.onclick=()=>{if(check.disabled)return;return run(async()=>result((await post('history-status',id,1))[0]),unknown);};
	cancel.onclick=()=>{if(cancel.disabled)return;return run(async()=>{await post('history-cancel',id,0);id=null;clearList();status.textContent='取消しました。再読込み。';},unknown);};
	back.onclick=()=>{if(back.disabled)return;return run(async()=>{await post('ui-close',new Uint8Array(0),0);clear();location.assign('/');},()=>{status.textContent='切替失敗。再入場してください。';});};
	// RAM試験はFlash確定操作から分離し、読戻しが一致するまで次の変更を許可しない。
	function equal(a,b){return !!a&&!!b&&a.length===b.length&&a.every((v,i)=>v===b[i]);}
	function diff(){
		trialDiff.replaceChildren();const a=configurationMap(trial.current),b=configurationMap(trial.target);
		b.actions.forEach((row,i)=>{if(row.some((v,j)=>v!==a.actions[i][j]))trialDiff.append(el('li','L'+Math.floor(i/44)+' Key '+i%44+': '+a.actions[i].join('/')+' → '+row.join('/')));});
		const x=configurationDance(trial.current),y=configurationDance(trial.target);if(!equal(x,y))trialDiff.append(el('li',describeDance(x,a)+' → '+describeDance(y,b)));const e=configurationExtensions(trial.current),f=configurationExtensions(trial.target);if(!equal(e,f))trialDiff.append(el('li','入力拡張: '+configurationExtensionRows(trial.current)+' → '+configurationExtensionRows(trial.target)));
	}
	function discardTrial(){trial=null;trialDiff.replaceChildren();}
	trialRead.onclick=()=>{if(trialRead.disabled)return;return run(async()=>{
		const rev=snapshot.diagnostic.revision,selected=snapshot.entries.find(e=>e.id===Number(item.value));if(!rev||!selected)throw Error('Invalid selection');
		const body=new Uint8Array(8),v=new DataView(body.buffer);v.setUint32(0,rev,true);v.setUint32(4,selected.id,true);
		const original=await post('configuration',new Uint8Array(0),configurationSizes),candidate=await post('history-image',body,original.length);configurationMap(original);configurationMap(candidate);
		trial={original,candidate,current:original,target:candidate,id:null,unknown:false};diff();status.textContent=equal(original,candidate)?'現用RAMと同一です。':'差分を確認し、RAM操作を予約してください。Flashは変更しません。';
	},()=>{discardTrial();status.textContent='候補取得失敗。再読込みしてください。';});};
	trialReserve.onclick=()=>{if(trialReserve.disabled)return;return run(async()=>{const reservation=await configurationPrepare(post,trial.current,trial.target);if(!reservation.some(Boolean))throw Error('Invalid reservation');trial.id=reservation;status.textContent='RAM予約済み。30秒以内に新規物理承認。';},()=>{trial.unknown='prepare';status.textContent='RAM予約結果不明。再送せずRAM状態を確認してください。';});};
	function verified(actual){configurationMap(actual);if(!equal(actual,trial.target))throw Error('Unexpected RAM');trial.current=actual;trial.id=null;trial.unknown=false;diff();status.textContent=equal(actual,trial.original)?'元のRAM設定を確認。Flashは変更していません。':'試験設定のRAM読戻し一致。Flashは変更していません。';}
	function trialUnknown(){trial.unknown='commit';status.textContent='結果未確認。再送せずRAM状態を確認してください。';}
	trialCommit.onclick=()=>{if(trialCommit.disabled)return;return run(async()=>{await post('configuration-commit',trial.id,0);const actual=await post('configuration',new Uint8Array(0),trial.current.length);verified(actual);},trialUnknown);};
	trialCancel.onclick=()=>{if(trialCancel.disabled)return;return run(async()=>{await post('configuration-cancel',trial.id,0);trial.id=null;status.textContent='RAM予約を取消しました。';},()=>{trial.unknown='cancel';status.textContent='RAM取消結果不明。再送せずRAM状態を確認してください。';});};
	trialCheck.onclick=()=>{if(trialCheck.disabled)return;return run(async()=>{const actual=await post('configuration',new Uint8Array(0),trial.current.length);if(equal(actual,trial.current)){configurationMap(actual);trial.id=null;trial.unknown=false;diff();status.textContent='現用RAMは操作前と一致しました。試験候補を保持しています。再適用する場合は明示的に新たな予約を行ってください。';return;}if(trial.unknown!=='commit'){throw Error('Unexpected RAM');}verified(actual);},()=>{status.textContent='RAM状態を確認できません。予約が残っている場合は期限後に再確認してください。再送は行いません。';});};
	trialRestore.onclick=()=>{if(trialRestore.disabled)return;trial.target=trial.original;diff();status.textContent='元の設定への差分を確認してRAM操作を予約してください。';sync();};
	trialDiscard.onclick=()=>{if(trialDiscard.disabled)return;discardTrial();status.textContent='試験候補を破棄しました。';sync();};
	trialKeep.onclick=()=>{if(trialKeep.disabled)return;return run(async()=>{await post('ui-close',new Uint8Array(0),0);clear();location.assign('/');},()=>{status.textContent='切替失敗。再入場してください。';});};
	function clear(){active=false;if(controller)controller.abort();client.invalidate();discardTrial();clearList();id=null;name.value='';status.textContent='';root.replaceChildren();sync();}
	root.replaceChildren(el('h2','本体履歴・プロファイル'),read,back,status,list,label('対象',item),label('操作',action),label('名称',name),label('復元時削除',evict),label('履歴枠',hist),label('プロファイル枠',profiles),label('縮小時削除（複数選択）',remove),preview,reserve,commit,cancel,check,el('h3','RAM試験適用（Flash保存なし）'),el('p','試験中は確定履歴操作を停止します。画面を離れると元のRAM画像は失われます。再起動で確定設定へ戻ります。'),trialRead,trialDiff,trialReserve,trialCommit,trialCancel,trialCheck,trialRestore,trialDiscard,trialKeep);sync();return {clear};
}
