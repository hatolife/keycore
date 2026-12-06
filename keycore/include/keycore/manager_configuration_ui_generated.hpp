#pragma once
// scripts/sync_manager_configuration_ui.py で生成する。直接編集しない。
namespace keycore { namespace manager_configuration_ui_detail {
static constexpr char after[]=R"HTML("><title>KeyCore Manager</title></head><body><main><h1>KeyCore Manager</h1><div id="editor"></div></main><script>'use strict';
function crc32(bytes){let c=0xffffffff;for(const b of bytes){c^=b;for(let i=0;i<8;i++)c=(c>>>1)^((c&1)?0xedb88320:0);}return (~c)>>>0;}
function validate(a,layers){const [u,m,l,f]=a;return a.length===4&&a.every(x=>Number.isInteger(x)&&x>=0&&x<=255)&&l<layers&&f<=2&&!(f===2&&(u||m||l))&&(!u||(u>=4&&u<224))&&!(l&&(m||(u&&f!==1)))&&!(f===1&&(!u||(!m&&!l)));}
function decode(bytes){
 if(bytes.length<20)throw Error('ファイルが短すぎます。');
 const v=new DataView(bytes.buffer,bytes.byteOffset,bytes.byteLength),layers=bytes[5],keys=v.getUint16(6,true),board=v.getUint32(8,true);
 if(String.fromCharCode(...bytes.slice(0,4))!=='KCKM'||bytes[4]!==1||layers<1||layers>32||keys<1||bytes.length!==16+4*keys*layers)throw Error('未対応の形式またはサイズです。');
 if(v.getUint32(bytes.length-4,true)!==crc32(bytes.subarray(0,-4)))throw Error('CRCが一致しません。');
 const actions=[];for(let p=12;p<bytes.length-4;p+=4){const a=Array.from(bytes.subarray(p,p+4));if(!validate(a,layers))throw Error('不正なアクションがあります。');actions.push(a);}
 return {keys,layers,board,actions};
}
function encode(m){
 if(!Number.isInteger(m.keys)||m.keys<1||m.keys>65535||!Number.isInteger(m.layers)||m.layers<1||m.layers>32||m.actions.length!==m.keys*m.layers||!Number.isInteger(m.board)||m.board<0||m.board>0xffffffff)throw Error('不正な設定です。');
 const b=new Uint8Array(16+4*m.actions.length),v=new DataView(b.buffer);b.set([75,67,75,77,1,m.layers]);v.setUint16(6,m.keys,true);v.setUint32(8,m.board,true);
 m.actions.forEach((a,i)=>{if(!validate(a,m.layers))throw Error('不正なアクションです。');b.set(a,12+4*i);});v.setUint32(b.length-4,crc32(b.subarray(0,-4)),true);return b;
}
// KCTDの正規形と全アクションを検査して、保存対象の実データを明示する。
function describeDance(data,m){
 const v=new DataView(data.buffer,data.byteOffset,data.byteLength);
 if(data.length<16||(data.length-16)%32||String.fromCharCode(...data.slice(0,4))!=='KCTD'||data[4]!==1||data[5]!==m.layers||v.getUint16(6,true)!==m.keys||v.getUint32(8,true)!==m.board||v.getUint32(data.length-4,true)!==crc32(data.subarray(0,-4)))throw Error('Tap Dance画像の形式・CRCが不正です。');
 const rows=[];let last=-1;
 for(let off=12;off<data.length-4;off+=32){
  const key=v.getUint16(off,true),layer=data[off+2],count=data[off+4],mask=data[off+5],term=v.getUint16(off+6,true),id=layer*m.keys+key;
  if(key>=m.keys||layer>=m.layers||id<=last||data[off+3]||count<1||count>3||(mask>>(count-1)))throw Error('Tap Dance割当が不正です。');
  last=id;
  const action=(at,used)=>{const a=Array.from(data.slice(off+at,off+at+4));if(!validate(a,m.layers)||a[3]||(!used&&a.some(Boolean)))throw Error('Tap DanceのActionが不正です。');return a.join('/');};
  const taps=[];for(let j=0;j<3;j++){const a=action(8+4*j,j<count);if(j<count)taps.push(a);}
  const hold=action(20,true),extra=[];for(let j=0;j<2;j++){const used=!!(mask&(1<<j)),a=action(24+4*j,used);if(used)extra.push((j+2)+'回Hold '+a);}
  rows.push('L'+layer+' Key '+key+': Tap '+taps.join(', ')+'; Hold '+hold+(extra.length?'; '+extra.join(', '):'')+'; '+(term?term+'ms':'既定時間'));
 }
 return rows.length?'Tap Dance '+rows.length+'割当（Usage/Mod/Layer/Flags）\n'+rows.join('\n'):'Tap Dance 割当なし';
}
function danceRows(data,m){
 describeDance(data,m);const v=new DataView(data.buffer,data.byteOffset,data.byteLength),rows=[];
 for(let off=12;off<data.length-4;off+=32){
  const action=n=>Array.from(data.slice(off+n,off+n+4)),count=data[off+4],mask=data[off+5];
  rows.push({key:v.getUint16(off,true),layer:data[off+2],term:v.getUint16(off+6,true),taps:Array.from({length:count},(_,i)=>action(8+4*i)),hold:action(20),multiHolds:[mask&1?action(24):null,mask&2?action(28):null]});
 }
 return rows;
}
function encodeDance(rows,m){
 const integer=(n,max)=>Number.isInteger(n)&&n>=0&&n<=max,action=a=>Array.isArray(a)&&validate(a,m.layers)&&a[3]===0;
 if(!Array.isArray(rows)||rows.length>32||!m.board)throw Error('Tap Danceの割当数または機種が不正です。');
 const ids=new Set();
 for(const r of rows){
  if(!r||typeof r!=='object'||Array.isArray(r)||Object.keys(r).sort().join(',')!=='hold,key,layer,multiHolds,taps,term'||!integer(r.key,m.keys-1)||!integer(r.layer,m.layers-1)||!integer(r.term,65535)||!Array.isArray(r.taps)||r.taps.length<1||r.taps.length>3||!r.taps.every(action)||!action(r.hold)||!Array.isArray(r.multiHolds)||r.multiHolds.length!==2||!r.multiHolds.every((a,i)=>a===null||(i+2<=r.taps.length&&action(a))))throw Error('Tap Dance割当の形式が不正です。');
  const id=r.layer*m.keys+r.key;if(ids.has(id))throw Error('Tap Dance割当が重複しています。');ids.add(id);
 }
 const data=new Uint8Array(16+32*rows.length),v=new DataView(data.buffer);data.set([75,67,84,68,1,m.layers]);v.setUint16(6,m.keys,true);v.setUint32(8,m.board,true);
 [...rows].sort((a,b)=>a.layer-b.layer||a.key-b.key).forEach((r,i)=>{
  const off=12+32*i;v.setUint16(off,r.key,true);data[off+2]=r.layer;data[off+4]=r.taps.length;v.setUint16(off+6,r.term,true);
  r.taps.forEach((a,j)=>data.set(a,off+8+4*j));data.set(r.hold,off+20);
  r.multiHolds.forEach((a,j)=>{if(a!==null){data[off+5]|=1<<j;data.set(a,off+24+4*j);}});
 });
 v.setUint32(data.length-4,crc32(data.subarray(0,-4)),true);describeDance(data,m);return data;
}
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
	const save=el('button','Flash保存を予約'),check=el('button','保存結果を確認');
	const importFile=el('input'),importButton=el('button','KCHIを編集候補に読み込む');importFile.type='file';importFile.accept='.kchi,application/octet-stream';
	const layer=el('select'),key=el('select'),changes=el('ul'),fields=[],dance=el('textarea'),danceEdit=el('button','Tap Dance編集を反映');
	dance.rows=12;dance.cols=60;dance.maxLength=65536;
	let active=true,busy=false,baseline=null,draft=null,reservation=null,controller=null,dirty=false,saving=false,confirmed=false;
	function labeled(name,input){const label=el('label',name+' ');label.append(input);return label;}
	function options(select,count){for(let i=0;i<count;i++){const o=el('option',String(i));o.value=String(i);select.append(o);}}
	for(let i=0;i<4;i++){const field=el('input');field.type='number';field.min='0';field.max='255';field.step='1';fields.push(field);}
	options(layer,5);options(key,44);status.setAttribute('role','status');
	function sync(){const editing=active&&!busy&&!!draft&&!reservation;read.disabled=!active||busy||!!reservation;prepare.disabled=!editing||!dirty;commit.disabled=!active||busy||!reservation;save.disabled=!editing||dirty;check.disabled=!active||busy||!reservation||!confirmed;commit.disabled=commit.disabled||confirmed;cancel.disabled=commit.disabled;commit.textContent=saving?'物理承認後にFlash保存':'物理承認後にRAM適用';edit.disabled=danceEdit.disabled=importButton.disabled=importFile.disabled=!editing;for(const f of [layer,key,...fields,dance]){f.disabled=!editing;}}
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
	read.onclick=()=>run(async()=>{clear();const image=await post('configuration',new Uint8Array(0),1952);configurationMap(image);baseline=image;draft=image.slice();display();displayDance();status.textContent='現用RAM設定を取得。';},'取得失敗。再接続して読み直してください。');
	layer.onchange=key.onchange=()=>{if(draft&&!busy&&!reservation){display();}};
	edit.onclick=()=>{if(!active||busy||!draft||reservation){return;}try{const map=configurationMap(draft),a=fields.map(f=>f.valueAsNumber);map.actions[Number(layer.value)*44+Number(key.value)]=a;draft.set(encode(map),16);dirty=draft.some((b,i)=>b!==baseline[i]);showChanges();status.textContent=dirty?'編集済み（未適用）。':'変更なし。';}catch(e){status.textContent='割当値が不正です。';}sync();};
	danceEdit.onclick=()=>{if(!active||busy||!draft||reservation){return;}try{if(dance.value.length>65536){throw Error('Input too long');}const data=encodeDance(JSON.parse(dance.value),configurationMap(draft));const next=draft.slice();next.fill(0,912);next.set(data,912);new DataView(next.buffer).setUint32(12,data.length,true);configurationMap(next);draft=next;dirty=draft.some((b,i)=>b!==baseline[i]);showChanges();displayDance();status.textContent=dirty?'編集済み（未適用）。':'変更なし。';}catch(e){status.textContent='Tap Dance割当が不正です。';}sync();};
	// 変換済みKCHIをRAM編集候補としてのみ受け付け、予約と物理承認は既存経路を使用する。
	importButton.onclick=async()=>{
		if(importButton.disabled){return;}
		const file=importFile.files&&importFile.files[0];if(!file||file.size!==1952){status.textContent='1952バイトのSS44用KCHIを選択してください。';return;}
		busy=true;sync();
		try{const image=new Uint8Array(await file.arrayBuffer());if(!active){return;}configurationMap(image);draft=image;dirty=draft.some((b,i)=>b!==baseline[i]);showChanges();display();displayDance();status.textContent=dirty?'KCHI読込み済み（未適用）。変更一覧を確認してください。':'変更なし。';}
		catch(e){if(active){status.textContent='KCHIが不正です。既存候補は変更していません。';}}
		finally{busy=false;importFile.value='';sync();}
	};
	prepare.onclick=()=>{if(!draft||!dirty||reservation){return;}return run(async()=>{const body=new Uint8Array(3904);body.set(baseline);body.set(draft,1952);const id=await post('configuration-prepare-edit',body,8);if(!id.some(Boolean)){throw Error('Invalid reservation');}reservation=id;status.textContent='予約済み。30秒以内に本体で新規物理承認し、RAM適用を押してください。';},'予約失敗。競合・権限・期限を確認して読み直してください。');};
	function saveResult(code){if(code===1){confirmed=true;status.textContent='保存処理中。結果を確認してください。';return;}reservation=null;saving=confirmed=false;if(code===2||code===3){status.textContent=code===2?'Flash保存完了。':'保存済み（変更なし）。';}else{clear();status.textContent='保存未完了または結果不明 ('+code+')。再送せず本体状態を確認してください。';}}
	save.onclick=()=>{if(save.disabled){return;}return run(async()=>{const id=await post('history-save-prepare-edit',baseline,8);if(!id.some(Boolean)){throw Error('Invalid reservation');}reservation=id;saving=true;status.textContent='保存予約済み。30秒以内に新規物理承認してください。';},'保存予約失敗。現用設定を読み直してください。');};
	check.onclick=()=>{if(check.disabled){return;}return run(async()=>saveResult((await post('history-status',reservation,1))[0]),'保存結果不明。再送せず本体状態を確認してください。');};
	commit.onclick=()=>{if(commit.disabled||!reservation){return;}return run(async()=>{if(saving){saveResult((await post('history-commit',reservation,1))[0]);return;}const id=reservation;reservation=null;await post('configuration-commit',id,0);const actual=await post('configuration',new Uint8Array(0),1952);configurationMap(actual);if(actual.some((b,i)=>b!==draft[i])){throw Error('Readback mismatch');}baseline=actual;draft=actual.slice();dirty=false;showChanges();display();displayDance();status.textContent='RAM適用・読戻し一致。Flashには保存していません。';},saving?'保存結果不明。再送せず本体状態を確認してください。':'適用結果未確認。再送せず、現用設定を読み直してください。');};
	cancel.onclick=()=>{if(cancel.disabled||!reservation){return;}return run(async()=>{await post(saving?'history-cancel':'configuration-cancel',reservation,0);reservation=null;saving=confirmed=false;status.textContent='予約を取消しました。';},'取消結果未確認。期限切れ後に読み直してください。');};
	const row=el('div');row.append(labeled('Layer ID',layer),labeled('Key ID',key));const values=el('div');fields.forEach((f,i)=>values.append(labeled(['HID Usage','Modifier mask','Target layer','Flags'][i],f)));
	root.replaceChildren(el('h2','SS44 キーマップ編集'),el('p','評価版：RAM適用と明示保存。認証情報は変更しません。Flags: 0=通常、1=Dual、2=透過。'),read,row,values,edit,el('h3','Tap Dance (JSON)'),el('p','最大32件。key, layer, term, taps（1〜3）, hold, multiHolds（2/3回目、未指定null）。Actionは[Usage,Mod,Layer,Flags]。空配列で全削除。'),dance,danceEdit,el('h3','変更一覧 (Usage, Modifier, Layer, Flags)'),changes,prepare,commit,cancel,status,save,check,el('h3','Vial移行済みKCHI'),el('p','オフライン移行ツールで変換・未対応設定を確認したKCHIを選択してください。読込みだけでは本体設定を変更しません。'),importFile,importButton);sync();
	return {clear(){active=false;if(controller){controller.abort();}clear();root.replaceChildren();sync();}};
}
const editor=mountConfigurationEditor(document.getElementById('editor'),document.querySelector('meta[name=keycore-csrf]').content);
window.addEventListener('pagehide',()=>editor.clear());
document.addEventListener('visibilitychange',()=>{if(document.hidden)editor.clear();});
</script></body></html>)HTML";
static constexpr char hash[]="ijyhk2bSWwmS9DXXqB1e6c/KMNs6GQMhtpiTGLrS5X4=";
}}
