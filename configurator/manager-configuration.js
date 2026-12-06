// SS44のKCHIを検査し、共通KCKM/KCTD Codecで編集する。
function configurationDance(image){return image.subarray(912,912+new DataView(image.buffer,image.byteOffset,image.byteLength).getUint32(12,true));}
function configurationMap(image){
	if(!(image instanceof Uint8Array)||image.length!==1952||String.fromCharCode(...image.slice(0,4))!=='KCHI'||image[4]!==1||image.slice(5,8).some(Boolean)){throw Error('Invalid KCHI');}
	const v=new DataView(image.buffer,image.byteOffset,image.byteLength),n=v.getUint32(12,true);
	if(v.getUint32(8,true)!==896||n<16||n>1040||(n-16)%32||image.slice(912+n).some(Boolean)){throw Error('Invalid KCHI sizes');}
	const map=decode(image.subarray(16,912));
	if(map.board!==0x53533434||map.layers!==5||map.keys!==44){throw Error('Invalid SS44 image');}
	describeDance(configurationDance(image),map);
	return map;
}
// 本体内の予約と物理承認が唯一の適用権限。通信失敗時に書込みを自動再送しない。
function mountConfigurationEditor(root,csrf){
	if(!root||typeof csrf!=='string'||!/^[0-9a-f]{32}$/.test(csrf)||globalThis.location.protocol!=='http:'){throw Error('Invalid Manager context');}
	const doc=root.ownerDocument,el=(tag,text='')=>{const e=doc.createElement(tag);e.textContent=text;return e;};
	const read=el('button','現用設定を読み込む'),prepare=el('button','変更を予約'),commit=el('button','物理承認後にRAM適用'),cancel=el('button','予約を取消'),status=el('p','未取得'),edit=el('button','編集を反映');
	const save=el('button','Flash保存を予約'),check=el('button','保存結果を確認'),history=el('button','履歴・プロファイル');
	const importFile=el('input'),importButton=el('button','KCHIを編集候補に読み込む');importFile.type='file';importFile.accept='.kchi,application/octet-stream';
	const layer=el('select'),key=el('select'),changes=el('ul'),fields=[],dance=el('textarea'),danceEdit=el('button','Tap Dance編集を反映');
	dance.rows=12;dance.cols=60;dance.maxLength=65536;
	let active=true,busy=false,baseline=null,draft=null,reservation=null,controller=null,dirty=false,saving=false,confirmed=false;
	function labeled(name,input){const label=el('label',name+' ');label.append(input);return label;}
	function options(select,count){for(let i=0;i<count;i++){const o=el('option',String(i));o.value=String(i);select.append(o);}}
	for(let i=0;i<4;i++){const field=el('input');field.type='number';field.min='0';field.max='255';field.step='1';fields.push(field);}
	options(layer,5);options(key,44);status.setAttribute('role','status');
	function sync(){history.disabled=!active||busy||!!reservation||dirty;const editing=active&&!busy&&!!draft&&!reservation;read.disabled=!active||busy||!!reservation;prepare.disabled=!editing||!dirty;commit.disabled=!active||busy||!reservation;save.disabled=!editing||dirty;check.disabled=!active||busy||!reservation||!confirmed;commit.disabled=commit.disabled||confirmed;cancel.disabled=commit.disabled;commit.textContent=saving?'物理承認後にFlash保存':'物理承認後にRAM適用';edit.disabled=danceEdit.disabled=importButton.disabled=importFile.disabled=!editing;for(const f of [layer,key,...fields,dance]){f.disabled=!editing;}}
	function clear(){baseline=draft=reservation=null;dirty=saving=confirmed=false;changes.replaceChildren();dance.value='';importFile.value='';for(const f of fields){f.value='';}}
	function showChanges(){const before=configurationMap(baseline),after=configurationMap(draft);changes.replaceChildren();after.actions.forEach((a,i)=>{if(a.some((v,j)=>v!==before.actions[i][j])){changes.append(el('li','Layer '+Math.floor(i/44)+' / Key '+i%44+': '+before.actions[i].join(',')+' → '+a.join(',')));}});const a=configurationDance(baseline),b=configurationDance(draft);if(a.length!==b.length||a.some((v,i)=>v!==b[i])){changes.append(el('li','Tap Dance: '+describeDance(a,before)+' → '+describeDance(b,after)));}}
	function displayDance(){dance.value=JSON.stringify(danceRows(configurationDance(draft),configurationMap(draft)),null,2);}
	function display(){const map=configurationMap(draft);const a=map.actions[Number(layer.value)*44+Number(key.value)];fields.forEach((f,i)=>{f.value=String(a[i]);});}
	async function post(path,body,size){
		const c=new AbortController();controller=c;const timer=setTimeout(()=>c.abort(),5000);
		try{
			const r=await fetch('/api/v1/'+path,{method:'POST',headers:{'Content-Type':'application/octet-stream','X-KeyCore-CSRF':csrf},body,credentials:'same-origin',mode:'same-origin',cache:'no-store',redirect:'error',referrerPolicy:'same-origin',signal:c.signal});
			if(!active||c.signal.aborted||r.status!==200||r.headers.get('Content-Type')!=='application/octet-stream'||r.headers.get('Content-Length')!==String(size)){throw Error('HTTP operation failed');}
			const data=new Uint8Array(await r.arrayBuffer());if(!active||c.signal.aborted||data.length!==size){throw Error('Invalid response');}return data;
		}finally{clearTimeout(timer);controller=null;}
	}
	async function run(task,failure){if(!active||busy){return;}busy=true;sync();try{await task();}catch(e){if(active){clear();status.textContent=failure;}}finally{busy=false;sync();}}
	read.onclick=()=>run(async()=>{clear();const image=await post('configuration',new Uint8Array(0),1952);configurationMap(image);baseline=image;draft=image.slice();display();displayDance();status.textContent='現用RAM設定を取得。';},'取得失敗。再接続。');
	layer.onchange=key.onchange=()=>{if(draft&&!busy&&!reservation){display();}};
	edit.onclick=()=>{if(!active||busy||!draft||reservation){return;}try{const map=configurationMap(draft),a=fields.map(f=>f.valueAsNumber);map.actions[Number(layer.value)*44+Number(key.value)]=a;const next=draft.slice();next.set(encode(map),16);configurationMap(next);draft=next;dirty=draft.some((b,i)=>b!==baseline[i]);showChanges();status.textContent=dirty?'編集済み（未適用）。':'変更なし。';}catch(e){status.textContent='割当値が不正です。';}sync();};
	danceEdit.onclick=()=>{if(!active||busy||!draft||reservation){return;}try{if(dance.value.length>65536){throw Error('Input too long');}const data=encodeDance(JSON.parse(dance.value),configurationMap(draft));const next=draft.slice();next.fill(0,912);next.set(data,912);new DataView(next.buffer).setUint32(12,data.length,true);configurationMap(next);draft=next;dirty=draft.some((b,i)=>b!==baseline[i]);showChanges();displayDance();status.textContent=dirty?'編集済み（未適用）。':'変更なし。';}catch(e){status.textContent='Tap Dance割当が不正です。';}sync();};
	// 変換済みKCHIをRAM編集候補としてのみ受け付け、予約と物理承認は既存経路を使用する。
	importButton.onclick=async()=>{
		if(importButton.disabled){return;}
		const file=importFile.files&&importFile.files[0];if(!file||file.size!==1952){status.textContent='SS44用KCHIを選択。';return;}
		busy=true;sync();
		try{const image=new Uint8Array(await file.arrayBuffer());if(!active){return;}configurationMap(image);draft=image;dirty=draft.some((b,i)=>b!==baseline[i]);showChanges();display();displayDance();status.textContent=dirty?'KCHI読込み済み（未適用）。':'変更なし。';}
		catch(e){if(active){status.textContent='KCHIが不正です。';}}
		finally{busy=false;importFile.value='';sync();}
	};
	prepare.onclick=()=>{if(!draft||!dirty||reservation){return;}return run(async()=>{const body=new Uint8Array(3904);body.set(baseline);body.set(draft,1952);const id=await post('configuration-prepare-edit',body,8);if(!id.some(Boolean)){throw Error('Invalid reservation');}reservation=id;status.textContent='予約済み。30秒以内に新規物理承認しRAM適用。';},'予約失敗。再読込み。');};
	function saveResult(code){if(code===1){confirmed=true;status.textContent='保存処理中。結果を確認してください。';return;}reservation=null;saving=confirmed=false;if(code===2||code===3){status.textContent=code===2?'Flash保存完了。':'保存済み（変更なし）。';}else{clear();status.textContent='保存未完了・不明 ('+code+')。再送せず本体を確認。';}}
	save.onclick=()=>{if(save.disabled){return;}return run(async()=>{const id=await post('history-save-prepare-edit',baseline,8);if(!id.some(Boolean)){throw Error('Invalid reservation');}reservation=id;saving=true;status.textContent='保存予約済み。30秒以内に新規物理承認。';},'保存予約失敗。現用設定を読み直してください。');};
	check.onclick=()=>{if(check.disabled){return;}return run(async()=>saveResult((await post('history-status',reservation,1))[0]),'保存結果不明。再送せず本体を確認。');};
	commit.onclick=()=>{if(commit.disabled||!reservation){return;}return run(async()=>{if(saving){saveResult((await post('history-commit',reservation,1))[0]);return;}const id=reservation;reservation=null;await post('configuration-commit',id,0);const actual=await post('configuration',new Uint8Array(0),1952);configurationMap(actual);if(actual.some((b,i)=>b!==draft[i])){throw Error('Readback mismatch');}baseline=actual;draft=actual.slice();dirty=false;showChanges();display();displayDance();status.textContent='RAM適用・読戻し一致。Flashには保存していません。';},saving?'保存結果不明。再送せず本体を確認。':'適用結果未確認。再送せず再読込み。');};
	cancel.onclick=()=>{if(cancel.disabled||!reservation){return;}return run(async()=>{await post(saving?'history-cancel':'configuration-cancel',reservation,0);reservation=null;saving=confirmed=false;status.textContent='予約を取消しました。';},'取消結果未確認。期限後に再読込み。');};
	history.onclick=()=>{if(history.disabled){return;}return run(async()=>{await post('ui-close',new Uint8Array(0),0);active=false;clear();root.replaceChildren();location.assign('/history');},'切替失敗。再入場してください。');};
	const row=el('div');row.append(labeled('Layer ID',layer),labeled('Key ID',key));const values=el('div');fields.forEach((f,i)=>values.append(labeled(['HID Usage','Modifier mask','Target layer','Flags'][i],f)));
	root.replaceChildren(el('h2','SS44 キーマップ編集'),el('p','RAM適用・明示保存。Flags: 0=通常、1=Dual、2=透過。'),read,row,values,edit,el('h3','Tap Dance (JSON)'),el('p','最大32件。key, layer, term, taps（1〜3）, hold, multiHolds（2/3回目、未指定null）。Actionは[Usage,Mod,Layer,Flags]。空配列で全削除。'),dance,danceEdit,el('h3','変更一覧 (Usage, Modifier, Layer, Flags)'),changes,prepare,commit,cancel,status,save,check,el('h3','Vial移行済みKCHI'),el('p','変換済みKCHI。'),importFile,importButton,history);sync();
	return {clear(){active=false;if(controller){controller.abort();}clear();root.replaceChildren();sync();}};
}
