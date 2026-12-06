// SS44のKCHIを検査し、既存KCKM Codecで編集する。Tap Dance領域は変更しない。
function configurationMap(image){
	if(!(image instanceof Uint8Array)||image.length!==1952||String.fromCharCode(...image.slice(0,4))!=='KCHI'||image[4]!==1||image.slice(5,8).some(Boolean)){throw Error('Invalid KCHI');}
	const v=new DataView(image.buffer,image.byteOffset,image.byteLength),n=v.getUint32(12,true);
	if(v.getUint32(8,true)!==896||n<16||n>1040||(n-16)%32||image.slice(912+n).some(Boolean)){throw Error('Invalid KCHI sizes');}
	const map=decode(image.subarray(16,912)),dance=image.subarray(912,912+n),d=new DataView(dance.buffer,dance.byteOffset,dance.byteLength);
	if(map.board!==0x53533434||map.layers!==5||map.keys!==44||String.fromCharCode(...dance.slice(0,4))!=='KCTD'||dance[4]!==1||dance[5]!==5||d.getUint16(6,true)!==44||d.getUint32(8,true)!==map.board||d.getUint32(n-4,true)!==crc32(dance.subarray(0,-4))){throw Error('Invalid SS44 image');}
	return map;
}
// 本体内の予約と物理承認が唯一の適用権限。通信失敗時に書込みを自動再送しない。
function mountConfigurationEditor(root,csrf){
	if(!root||typeof csrf!=='string'||!/^[0-9a-f]{32}$/.test(csrf)||globalThis.location.protocol!=='http:'){throw Error('Invalid Manager context');}
	const doc=root.ownerDocument,el=(tag,text='')=>{const e=doc.createElement(tag);e.textContent=text;return e;};
	const read=el('button','現用設定を読み込む'),prepare=el('button','変更を予約'),commit=el('button','物理承認後にRAM適用'),cancel=el('button','予約を取消'),status=el('p','未取得'),edit=el('button','編集を反映');
	const layer=el('select'),key=el('select'),changes=el('ul'),fields=[];
	let active=true,busy=false,baseline=null,draft=null,reservation=null,controller=null,dirty=false;
	function labeled(name,input){const label=el('label',name+' ');label.append(input);return label;}
	function options(select,count){for(let i=0;i<count;i++){const o=el('option',String(i));o.value=String(i);select.append(o);}}
	for(let i=0;i<4;i++){const field=el('input');field.type='number';field.min='0';field.max='255';field.step='1';fields.push(field);}
	options(layer,5);options(key,44);status.setAttribute('role','status');
	function sync(){const editing=active&&!busy&&!!draft&&!reservation;read.disabled=!active||busy||!!reservation;prepare.disabled=!editing||!dirty;commit.disabled=!active||busy||!reservation;cancel.disabled=commit.disabled;edit.disabled=!editing;for(const f of [layer,key,...fields]){f.disabled=!editing;}}
	function clear(){baseline=draft=reservation=null;dirty=false;changes.replaceChildren();for(const f of fields){f.value='';}}
	function showChanges(){const before=configurationMap(baseline),after=configurationMap(draft);changes.replaceChildren();after.actions.forEach((a,i)=>{if(a.some((v,j)=>v!==before.actions[i][j])){changes.append(el('li','Layer '+Math.floor(i/44)+' / Key '+i%44+': '+before.actions[i].join(',')+' → '+a.join(',')));}});}
	function display(){const map=configurationMap(draft);const a=map.actions[Number(layer.value)*44+Number(key.value)];fields.forEach((f,i)=>{f.value=String(a[i]);});}
	async function post(path,body,size){
		const c=new AbortController();controller=c;const timer=setTimeout(()=>c.abort(),5000);
		try{
			const r=await fetch('/api/v1/'+path,{method:'POST',headers:{'Content-Type':'application/octet-stream','X-KeyCore-CSRF':csrf},body,credentials:'same-origin',mode:'same-origin',cache:'no-store',redirect:'error',referrerPolicy:'no-referrer',signal:c.signal});
			if(!active||c.signal.aborted||r.status!==200||r.headers.get('Content-Type')!=='application/octet-stream'||r.headers.get('Content-Length')!==String(size)){throw Error('HTTP operation failed');}
			const data=new Uint8Array(await r.arrayBuffer());if(!active||c.signal.aborted||data.length!==size){throw Error('Invalid response');}return data;
		}finally{clearTimeout(timer);controller=null;}
	}
	async function run(task,failure){if(!active||busy){return;}busy=true;sync();try{await task();}catch(e){if(active){clear();status.textContent=failure;}}finally{busy=false;sync();}}
	read.onclick=()=>run(async()=>{clear();const image=await post('configuration',new Uint8Array(0),1952);configurationMap(image);baseline=image;draft=image.slice();display();status.textContent='現用RAM設定を取得。';},'取得失敗。再接続して読み直してください。');
	layer.onchange=key.onchange=()=>{if(draft&&!busy&&!reservation){display();}};
	edit.onclick=()=>{if(!active||busy||!draft||reservation){return;}try{const map=configurationMap(draft),a=fields.map(f=>f.valueAsNumber);map.actions[Number(layer.value)*44+Number(key.value)]=a;draft.set(encode(map),16);dirty=draft.some((b,i)=>b!==baseline[i]);showChanges();status.textContent=dirty?'編集済み（未適用）。':'変更なし。';}catch(e){status.textContent='割当値が不正です。';}sync();};
	prepare.onclick=()=>{if(!draft||!dirty||reservation){return;}return run(async()=>{const body=new Uint8Array(3904);body.set(baseline);body.set(draft,1952);const id=await post('configuration-prepare-edit',body,8);if(!id.some(Boolean)){throw Error('Invalid reservation');}reservation=id;status.textContent='予約済み。30秒以内に本体で新規物理承認し、RAM適用を押してください。';},'予約失敗。競合・権限・期限を確認して読み直してください。');};
	commit.onclick=()=>{if(!reservation){return;}return run(async()=>{const id=reservation;reservation=null;await post('configuration-commit',id,0);const actual=await post('configuration',new Uint8Array(0),1952);configurationMap(actual);if(actual.some((b,i)=>b!==draft[i])){throw Error('Readback mismatch');}baseline=actual;draft=actual.slice();dirty=false;showChanges();display();status.textContent='RAM適用・読戻し一致。Flashには保存していません。';},'適用結果未確認。再送せず、現用設定を読み直してください。');};
	cancel.onclick=()=>{if(!reservation){return;}return run(async()=>{await post('configuration-cancel',reservation,0);reservation=null;status.textContent='予約を取消しました。';},'取消結果未確認。期限切れ後に読み直してください。');};
	const row=el('div');row.append(labeled('Layer ID',layer),labeled('Key ID',key));const values=el('div');fields.forEach((f,i)=>values.append(labeled(['HID Usage','Modifier mask','Target layer','Flags'][i],f)));
	root.replaceChildren(el('h2','SS44 キーマップ編集'),el('p','評価版：RAM適用のみ。Tap Dance領域と認証情報は変更しません。Flags: 0=通常、1=Dual、2=透過。'),read,row,values,edit,el('h3','変更一覧 (Usage, Modifier, Layer, Flags)'),changes,prepare,commit,cancel,status);sync();
	return {clear(){active=false;if(controller){controller.abort();}clear();root.replaceChildren();sync();}};
}
