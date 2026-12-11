// SS44のKCHI v1/v2を検査し、共通KCKM/KCTD/KCIX Codecで編集する。
const configurationSizes=[1952,3072],extensionGeometry={board:0x53533434,keys:44,layers:5,reserved:(1n<<18n)|(1n<<20n)|(1n<<21n)};
function configurationHeader(image){return image[4]===2?24:16;}
function configurationDance(image){const start=configurationHeader(image)+896;return image.subarray(start,start+new DataView(image.buffer,image.byteOffset,image.byteLength).getUint32(12,true));}
function configurationExtensions(image){const start=configurationHeader(image)+896+configurationDance(image).length;return image.subarray(start,start+(image[4]===2?new DataView(image.buffer,image.byteOffset,image.byteLength).getUint32(16,true):0));}
function configurationMap(image){
	if(!(image instanceof Uint8Array)||!configurationSizes.includes(image.length)||String.fromCharCode(...image.slice(0,4))!=='KCHI'||image[4]!==configurationSizes.indexOf(image.length)+1||image.slice(5,8).some(Boolean)){throw Error('Invalid KCHI');}
	const v=new DataView(image.buffer,image.byteOffset,image.byteLength),n=v.getUint32(12,true),header=configurationHeader(image),ext=header===24?v.getUint32(16,true):0;
	if(v.getUint32(8,true)!==896||n<16||n>1040||(n-16)%32||ext>1112||(ext&&ext<24)||(header===24&&image.slice(20,24).some(Boolean))||image.slice(header+896+n+ext).some(Boolean)){throw Error('Invalid KCHI sizes');}
	const map=decode(image.subarray(header,header+896));
	if(map.board!==0x53533434||map.layers!==5||map.keys!==44){throw Error('Invalid SS44 image');}
	describeDance(configurationDance(image),map);if(ext){KeyCoreInputExtensions.decode(configurationExtensions(image),extensionGeometry);}
	return map;
}
function configurationPack(version,map,dance,extensions){
	if((version!==1&&version!==2)||(version===1&&extensions.length)||dance.length>1040||extensions.length>1112){throw Error('Invalid configuration parts');}
	const image=new Uint8Array(configurationSizes[version-1]),v=new DataView(image.buffer);image.set([75,67,72,73,version]);
	const offset=configurationHeader(image);v.setUint32(8,896,true);v.setUint32(12,dance.length,true);if(version===2)v.setUint32(16,extensions.length,true);
	image.set(encode(map),offset);image.set(dance,offset+896);image.set(extensions,offset+896+dance.length);configurationMap(image);return image;
}
function configurationExtensionRows(image){
	const data=configurationExtensions(image),c=data.length?KeyCoreInputExtensions.decode(data,extensionGeometry):{combos:[],steps:[],triggers:[],overrides:[],comboTerm:30,macroKey:64};
	return JSON.stringify(c,(_,v)=>typeof v==='bigint'?String(v):v,2);
}
function configurationEncodeExtensions(text){
	const c=JSON.parse(text);if(!c||!Array.isArray(c.combos)){throw Error('Invalid KCIX');}
	for(const r of c.combos){if(!r||typeof r.keys!=='string'||!/^(0|[1-9][0-9]{0,19})$/.test(r.keys)){throw Error('Invalid key mask');}r.keys=BigInt(r.keys);}
	const data=KeyCoreInputExtensions.encode(c,extensionGeometry);
	return data.length===24&&c.comboTerm===30&&c.macroKey===64&&!c.tappingTerm&&!c.debounceMs&&!c.tapOnPress?new Uint8Array(0):data;
}
async function configurationPrepare(post,base,candidate){
	configurationMap(base);configurationMap(candidate);if(base.length!==candidate.length){throw Error('Image version mismatch');}
	if(base[4]===1){const body=new Uint8Array(base.length*2);body.set(base);body.set(candidate,base.length);return post('configuration-prepare-edit',body,8);}
	const token=await post('configuration-prepare-base',base,8);if(!token.some(Boolean)){throw Error('Invalid base token');}
	const body=new Uint8Array(8+candidate.length);body.set(token);body.set(candidate,8);return post('configuration-prepare-candidate',body,8);
}
function configurationResponseSize(response,size){const n=Number(response.headers.get('Content-Length'));if(response.headers.get('Content-Length')!==String(n)||!(Array.isArray(size)?size.includes(n):size===n)){throw Error('Invalid response size');}return n;}

// 履歴結果の通信値は1～10。0 (Idle) は予約に紐づく結果として受理しない。
function configurationHistoryResult(data){const code=data[0];if(data.length!==1||!Number.isInteger(code)||code<1||code>10){throw Error('Invalid history operation result');}return code;}
async function configurationReadResponse(response,size,current){
	let reader=null;
	try{
		if(!current()||response.status!==200||response.headers.get('Content-Type')!=='application/octet-stream'){throw Error('HTTP operation failed');}
		const n=configurationResponseSize(response,size),data=new Uint8Array(n);let offset=0;
		if(response.body){reader=response.body.getReader();for(;;){const {value,done}=await reader.read();if(!current()){throw Error('Invalid response');}if(done){break;}if(!(value instanceof Uint8Array)||value.length>n-offset){throw Error('Invalid response');}data.set(value,offset);offset+=value.length;}}
		if(offset!==n){throw Error('Invalid response');}return data;
	}catch(error){if(reader){reader.cancel().catch(()=>{});}else if(response.body){response.body.cancel().catch(()=>{});}throw error;}
	finally{if(reader){reader.releaseLock();}}
}
// 本体内の予約と物理承認が唯一の適用権限。通信失敗時に書込みを自動再送しない。
function mountConfigurationEditor(root,csrf){
	if(!root||typeof csrf!=='string'||!/^[0-9a-f]{32}$/.test(csrf)||globalThis.location.protocol!=='http:'){throw Error('Invalid Manager context');}
	const doc=root.ownerDocument,el=(tag,text='')=>{const e=doc.createElement(tag);e.textContent=text;return e;};
	const read=el('button','現用設定を読み込む'),prepare=el('button','変更を予約'),commit=el('button','物理承認後にRAM適用'),cancel=el('button','予約を取消'),status=el('p','未取得'),edit=el('button','編集を反映');
	const save=el('button','Flash保存を予約'),check=el('button','保存結果を確認'),history=el('button','履歴・プロファイル'),discard=el('button','未適用の編集候補を破棄');
	const importFile=el('input'),importButton=el('button','KCHIを編集候補に読み込む');importFile.type='file';importFile.accept='.kchi,application/octet-stream';
	const layer=el('select'),key=el('select'),changes=el('ul'),fields=[],dance=el('textarea'),danceEdit=el('button','Tap Dance編集を反映');
	const keyLayout=el('section'),keyButtons=[];keyLayout.setAttribute('class','key-layout');keyLayout.setAttribute('aria-label','SS44物理キー配置');
	const usageNames=new Map([[0,'なし'],[0x87,'ろ'],[0x88,'かな'],[0x89,'円'],[0x8a,'変換'],[0x8b,'無変換']]);
	for(const [start,names] of [[4,Array.from('ABCDEFGHIJKLMNOPQRSTUVWXYZ')],[30,Array.from('1234567890')],[40,['Enter','Esc','Backspace','Tab','Space','-','=','[',']','Backslash','Non-US #',';','Quote','Grave',',','.','/','Caps Lock']],[58,Array.from({length:12},(_,i)=>'F'+(i+1))],[70,['Print Screen','Scroll Lock','Pause','Insert','Home','Page Up','Delete','End','Page Down','Right','Left','Down','Up']]]){names.forEach((name,i)=>usageNames.set(start+i,name));}
	const usageName=u=>usageNames.get(u)||'HID '+u;
	const modifiers=m=>['Ctrl','Shift','Alt','GUI','RCtrl','RShift','RAlt','RGUI'].filter((_,i)=>m&(1<<i)).join('+');
	function actionName(a){const [u,m,l,f]=a;if(f===2){return '透過';}if(f===1){return usageName(u)+' / '+(l?'L'+l:modifiers(m));}if(l){return 'L'+l;}if(!u){return m?modifiers(m):'無効';}return (m?modifiers(m)+'+':'')+usageName(u);}
	// 既存Actionの全有効範囲を選択式で表現し、数値編集と同じ検査を通す。
	const named=el('fieldset'),kind=el('select'),usage=el('select'),target=el('select'),namedEdit=el('button','キー割当を編集候補に反映'),modFields=[];
	function option(select,value,label){const o=el('option',label);o.value=String(value);select.append(o);}
	for(const [value,label] of [['normal','通常キー / 修飾 / 無効'],['modtap','Mod Tap'],['layertap','Layer Tap'],['layer','レイヤー保持'],['transparent','透過']]){option(kind,value,label);}
	option(usage,0,'なし');for(let u=4;u<224;u++){option(usage,u,usageName(u)+' ('+u+')');}for(let l=1;l<5;l++){option(target,l,'Layer '+l);}
	const modPanel=el('div');for(const name of ['Ctrl','Shift','Alt','GUI','RCtrl','RShift','RAlt','RGUI']){const f=el('input');f.type='checkbox';f.checked=false;modFields.push(f);modPanel.append(labeled(name,f));}
	named.append(el('legend','キー割当'),el('p','選択したキーの編集候補。キー・レイヤーの選択を変えると未反映の入力欄はリセットされます。'),labeled('割当の種類',kind),labeled('キー名',usage),labeled('保持レイヤー',target),modPanel,namedEdit);
	function syncNamed(editing){kind.disabled=namedEdit.disabled=!editing;usage.disabled=!editing||!['normal','modtap','layertap'].includes(kind.value);target.disabled=!editing||!['layer','layertap'].includes(kind.value);for(const f of modFields){f.disabled=!editing||!['normal','modtap'].includes(kind.value);}}
	function setNamed(a){const [u,m,l,f]=a;kind.value=f===2?'transparent':f===1?(l?'layertap':'modtap'):l?'layer':'normal';usage.value=String(u);target.value=String(l||1);modFields.forEach((f,i)=>{f.checked=!!(m&(1<<i));});}
	function namedAction(){const u=Number(usage.value),l=Number(target.value),m=modFields.reduce((v,f,i)=>v|(f.checked?1<<i:0),0);if(usage.value!==String(u)||target.value!==String(l)||!Number.isInteger(l)||l<1||l>4){throw Error('Invalid selection');}switch(kind.value){case 'normal':return [u,m,0,0];case 'modtap':return [u,m,0,1];case 'layertap':return [u,0,l,1];case 'layer':return [0,0,l,0];case 'transparent':return [0,0,0,2];default:throw Error('Invalid action kind');}}
	kind.onchange=()=>{if(!kind.disabled){syncNamed(true);}};
	const halves=el('div');halves.setAttribute('class','keyboard-halves');keyLayout.append(el('h3','物理キー配置'),el('p','上面視のキー順。狭い画面では左右を縦に表示します。表示は選択中レイヤーの編集候補です。'),halves);
	const positions=ss44Positions();
	for(const side of [0,1]){const half=el('div');half.setAttribute('class','keyboard-half');half.append(el('p',side?'右手':'左手'));for(let row=0;row<4;row++){const line=el('div');line.setAttribute('class',row===3?'keyboard-row thumbs':'keyboard-row');for(const p of positions.filter(p=>Math.floor(p.id/22)===side&&Math.floor(p.y)===row)){const button=el('button'),caption=el('span'),ident=el('small',String(p.id));button.type='button';button.setAttribute('data-key-id',String(p.id));button.append(caption,ident);button.onclick=()=>{if(button.disabled){return;}key.value=String(p.id);display();};keyButtons.push({id:p.id,button,caption});line.append(button);}half.append(line);}halves.append(half);}
	function displayLayout(map){const selected=Number(key.value),offset=Number(layer.value)*44;for(const {id,button,caption} of keyButtons){const label=map?actionName(map.actions[offset+id]):'—';caption.textContent=label;button.setAttribute('aria-label','キー '+id+' '+label);button.setAttribute('title','キー '+id+' '+label);button.setAttribute('aria-pressed',String(id===selected));}}
	dance.rows=12;dance.cols=60;dance.maxLength=65536;
	const danceTiming=el('fieldset'),danceBinding=el('select'),danceTerm=el('input'),danceTimingEdit=el('button','Tap Dance時間を編集候補に反映');
	danceTerm.type='number';danceTerm.min='0';danceTerm.max='65535';danceTerm.step='1';
	danceTiming.append(el('legend','Tap Dance個別判定時間'),el('p','登録済み割当を選択して時間だけを変更します。0はボード既定値、1〜65535msは個別時間です。'),labeled('対象割当',danceBinding),labeled('判定時間 (ms)',danceTerm),danceTimingEdit,el('p','新規割当・削除・アクション変更は下の専用欄または詳細JSONで行います。最大32件。key, layer, term, taps（1〜3）, hold, multiHolds（2/3回目、未指定null）。Actionは[Usage,Mod,Layer,Flags]。空配列で全削除。'));
	let danceBindings=[];
	// Tap Danceの通常Actionだけを選択式で編集する。Dual/透過はKCTDに含めない。
	const danceFull=el('details'),danceKey=el('select'),danceLayer=el('select'),danceCount=el('select'),fullTerm=el('input'),danceApply=el('button','Tap Dance割当を編集候補に反映'),danceRemove=el('button','選択したTap Dance割当を削除'),fullState=el('p');
	options(danceKey,44);options(danceLayer,5);for(let n=1;n<=3;n++){option(danceCount,n,n+'回');}fullTerm.type='number';fullTerm.min='0';fullTerm.max='65535';fullTerm.step='1';
	function danceActionEditor(title,optional){const panel=el('fieldset'),u=el('select'),l=el('select'),enabled=el('input'),mods=[];enabled.type='checkbox';option(u,0,'なし');for(let n=4;n<224;n++){option(u,n,usageName(n)+' ('+n+')');}option(l,0,'なし');for(let n=1;n<5;n++){option(l,n,'Layer '+n);}panel.append(el('legend',title));if(optional){panel.append(labeled(title+'を指定',enabled));}panel.append(labeled(title+' キー名',u),labeled(title+' 保持レイヤー',l));const row=el('div');for(const name of ['Ctrl','Shift','Alt','GUI','RCtrl','RShift','RAlt','RGUI']){const f=el('input');f.type='checkbox';mods.push(f);row.append(labeled(title+' '+name,f));}panel.append(row);
		function set(a){enabled.checked=!!a;const [key,mask,layer]=a||[0,0,0,0];u.value=String(key);l.value=String(layer);mods.forEach((f,i)=>{f.checked=!!(mask&(1<<i));});}
		function sync(editing,shown){panel.hidden=!shown;enabled.disabled=!editing||!shown;const active=editing&&shown&&(!optional||enabled.checked);l.disabled=!active;u.disabled=!active||l.value!=='0';for(const f of mods){f.disabled=u.disabled;}}
		function get(){if(optional&&!enabled.checked){return null;}const layer=Number(l.value),key=Number(u.value),mask=mods.reduce((v,f,i)=>v|(f.checked?1<<i:0),0);if(l.value!==String(layer)||u.value!==String(key)){throw Error('Invalid dance action');}return layer?[0,0,layer,0]:[key,mask,0,0];}
		l.onchange=enabled.onchange=()=>{if(!l.disabled||!enabled.disabled){syncDanceFull(!danceApply.disabled);}};return {panel,set,sync,get};}
	const tapEditors=[1,2,3].map(n=>danceActionEditor('Tap '+n,false)),holdEditor=danceActionEditor('Hold 1',false),multiEditors=[2,3].map(n=>danceActionEditor('Hold '+n,true));
	danceFull.append(el('summary','Tap Dance割当の新規登録・編集・削除'),el('p','キーとレイヤーを選択して割当を編集します。未反映の入力欄は対象選択変更・別の設定編集反映・読戻し時にリセットされます。削除は編集候補だけに作用します。'),labeled('Dance対象キー',danceKey),labeled('Dance対象レイヤー',danceLayer),fullState,labeled('Tap回数',danceCount),labeled('Dance判定時間 (ms)',fullTerm));for(const e of [...tapEditors,holdEditor,...multiEditors]){danceFull.append(e.panel);}danceFull.append(danceApply,danceRemove);danceTiming.append(danceFull);
	function fullBinding(){return danceBindings.find(r=>String(r.key)===danceKey.value&&String(r.layer)===danceLayer.value);}
	function showDanceFull(){const r=fullBinding();fullState.textContent=r?'既存割当を編集':'新規割当（未登録）';danceCount.value=String(r?r.taps.length:1);fullTerm.value=String(r?r.term:0);tapEditors.forEach((e,i)=>e.set(r?r.taps[i]:null));holdEditor.set(r?r.hold:null);multiEditors.forEach((e,i)=>e.set(r?r.multiHolds[i]:null));}
	function syncDanceFull(editing){const count=Number(danceCount.value);for(const f of [danceKey,danceLayer,danceCount,fullTerm,danceApply]){f.disabled=!editing;}danceRemove.disabled=!editing||!fullBinding();tapEditors.forEach((e,i)=>e.sync(editing,i<count));holdEditor.sync(editing,true);multiEditors.forEach((e,i)=>e.sync(editing,i+2<=count));}
	danceKey.onchange=danceLayer.onchange=()=>{if(!danceKey.disabled){showDanceFull();syncDanceFull(true);}};danceCount.onchange=()=>{if(!danceCount.disabled){syncDanceFull(true);}};
	const extPanel=el('section'),extensions=el('textarea'),extensionsEdit=el('button','入力拡張編集を反映');extensions.rows=16;extensions.cols=60;extensions.maxLength=65536;extPanel.hidden=true;
	const timing=el('fieldset'),timingEdit=el('button','入力時間を編集候補に反映'),advanced=el('details'),policy=el('select');
	for(const [value,label] of [['hold','Hold優先（従来）'],['tap','Tap優先（高速入力向け）']]){const option=el('option',label);option.value=value;policy.append(option);}
	const timingSpecs=[['tappingTerm','Tap Hold判定時間 (ms)',0,10000,0],['debounceMs','デバウンス時間 (ms)',0,100,0],['comboTerm','Combo同時押し受付時間 (ms)',1,100,30]];
	const timingFields=timingSpecs.map(([name,label,min,max])=>{const f=el('input');f.type='number';f.min=String(min);f.max=String(max);f.step='1';return f;});
	timing.append(el('legend','入力時間設定'),el('p','Tap Holdとデバウンスの0はボード既定値。Comboは1〜100ms。物理承認時間は変えません。'),el('p','Hold優先は別キー押下でHoldを確定。Tap優先は判定時間未満の別キー押下で先にTapを送ります。修飾/レイヤーを使う場合は判定時間以上押してください。'));
	timingFields.forEach((f,i)=>{const row=el('div');row.append(labeled(timingSpecs[i][1],f));timing.append(row);});timing.append(labeled('Tap Holdの割込み方針',policy),timingEdit);
	advanced.append(el('summary','詳細設定 (KCIX JSON)'),el('p','Comboのkeysは10進数文字列の物理キービット集合。Macro opは0=Press/1=Release/2=Wait。One ShotとOverrideも同時編集できます。'),extensions,extensionsEdit);
	extPanel.append(timing,advanced);
	let active=true,busy=false,baseline=null,draft=null,reservation=null,controller=null,dirty=false,saving=false,confirmed=false,recovering=false;
	function labeled(name,input){const label=el('label',name+' ');input.setAttribute('aria-label',name);label.append(input);return label;}
	function options(select,count){for(let i=0;i<count;i++){const o=el('option',String(i));o.value=String(i);select.append(o);}}
	for(let i=0;i<4;i++){const field=el('input');field.type='number';field.min='0';field.max='255';field.step='1';fields.push(field);}
	options(layer,5);options(key,44);status.setAttribute('role','status');
	function sync(){history.disabled=!active||busy||!!reservation||dirty;const editing=active&&!busy&&!!draft&&!reservation&&!recovering;read.disabled=!active||busy||!!reservation||(dirty&&!recovering);discard.disabled=!active||busy||!!reservation||!dirty;discard.hidden=!dirty;prepare.disabled=!editing||!dirty;commit.disabled=!active||busy||!reservation;save.disabled=!editing||dirty;check.disabled=!active||busy||!reservation||!confirmed;commit.disabled=commit.disabled||confirmed;cancel.disabled=commit.disabled;commit.textContent=saving?'物理承認後にFlash保存':'物理承認後にRAM適用';edit.disabled=danceEdit.disabled=importButton.disabled=importFile.disabled=!editing;for(const f of [layer,key,...fields,dance]){f.disabled=!editing;}for(const {button} of keyButtons){button.disabled=!editing;}syncNamed(editing);syncDanceFull(editing);danceBinding.disabled=!editing||!danceBindings.length;danceTerm.disabled=danceTimingEdit.disabled=danceBinding.disabled;extPanel.hidden=!draft||draft[4]!==2;extensions.disabled=extensionsEdit.disabled=timingEdit.disabled=!editing||extPanel.hidden;for(const f of [...timingFields,policy]){f.disabled=timingEdit.disabled;}syncNavigation();}
	function clear(){baseline=draft=reservation=null;dirty=saving=confirmed=recovering=false;changes.replaceChildren();danceBindings=[];danceBinding.replaceChildren();danceTerm.value='';showDanceFull();dance.value=extensions.value='';importFile.value='';policy.value='hold';for(const f of [...fields,...timingFields]){f.value='';}setNamed([0,0,0,0]);displayLayout(null);}
	function showChanges(){const before=configurationMap(baseline),after=configurationMap(draft);changes.replaceChildren();after.actions.forEach((a,i)=>{if(a.some((v,j)=>v!==before.actions[i][j])){const keyId=i%44,previous=before.actions[i],item=el('li','Layer '+Math.floor(i/44)+' / '+(keyId<22?'左手':'右手')+' Key '+keyId+': '+actionName(previous)+' → '+actionName(a));item.setAttribute('title',previous.join(',')+' → '+a.join(','));changes.append(item);}});const a=configurationDance(baseline),b=configurationDance(draft);if(a.length!==b.length||a.some((v,i)=>v!==b[i])){changes.append(el('li','Tap Dance: '+describeDance(a,before)+' → '+describeDance(b,after)));}const x=configurationExtensions(baseline),y=configurationExtensions(draft);if(x.length!==y.length||x.some((v,i)=>v!==y[i])){changes.append(el('li','入力拡張: '+configurationExtensionRows(baseline)+' → '+configurationExtensionRows(draft)));}}
	function displayDanceTerm(){const selected=danceBindings.find(r=>r.layer+':'+r.key===danceBinding.value);danceTerm.value=selected?String(selected.term):'';}
	function displayDance(){const previous=danceBinding.value;danceBindings=danceRows(configurationDance(draft),configurationMap(draft));danceBinding.replaceChildren();for(const r of danceBindings){const option=el('option','Layer '+r.layer+' / Key '+r.key);option.value=r.layer+':'+r.key;danceBinding.append(option);}if(danceBindings.length){danceBinding.value=danceBindings.some(r=>r.layer+':'+r.key===previous)?previous:danceBinding.children[0].value;}displayDanceTerm();showDanceFull();dance.value=JSON.stringify(danceBindings,null,2);extensions.value=draft[4]===2?configurationExtensionRows(draft):'';const c=extensions.value?JSON.parse(extensions.value):null;timingFields.forEach((f,i)=>{const [name,,,,fallback]=timingSpecs[i];f.value=c?String(c[name]??fallback):'';});policy.value=c&&c.tapOnPress?'tap':'hold';}
	function display(){const map=configurationMap(draft);const a=map.actions[Number(layer.value)*44+Number(key.value)];fields.forEach((f,i)=>{f.value=String(a[i]);});setNamed(a);displayLayout(map);}
	async function post(path,body,size){
		const c=new AbortController();controller=c;const timer=setTimeout(()=>c.abort(),5000);
		try{
			const r=await fetch('/api/v1/'+path,{method:'POST',headers:{'Content-Type':'application/octet-stream','X-KeyCore-CSRF':csrf},body,credentials:'same-origin',mode:'same-origin',cache:'no-store',redirect:'error',referrerPolicy:'same-origin',signal:c.signal});
			return await configurationReadResponse(r,size,()=>active&&!c.signal.aborted);
		}finally{clearTimeout(timer);controller=null;}
	}
	async function run(task,failure){if(!active||busy){return;}busy=true;sync();try{await task();}catch(e){if(active){if(typeof failure==='function'){failure();}else{clear();status.textContent=failure;}}}finally{busy=false;sync();}}
	read.onclick=()=>{if(read.disabled){return;}if(recovering){return run(async()=>{const image=await post('configuration',new Uint8Array(0),configurationSizes);configurationMap(image);if(recovering==='save-prepare'){baseline=image;draft=image.slice();dirty=recovering=false;showChanges();display();displayDance();status.textContent='現用RAM設定を取得。保存予約を再操作できます。Flash保存状態は別です。';return;}if(recovering==='commit'&&image.length===draft.length&&image.every((b,i)=>b===draft[i])){baseline=image;draft=image.slice();dirty=recovering=false;showChanges();display();displayDance();status.textContent='現用RAM設定を取得。適用候補と読戻しが一致しました。Flash保存状態は別です。';return;}if(image.length!==baseline.length||image.some((b,i)=>b!==baseline[i])){status.textContent='現用RAM設定が変更されています。候補を明示破棄してから再読込みしてください。';return;}recovering=false;status.textContent='現用RAM設定を取得。変更前画像が一致したため編集候補を保持しました。予約結果が不明な場合は期限後に手動で再予約してください。';},()=>{status.textContent='再読込み失敗。編集候補を保持しています。';});}return run(async()=>{clear();const image=await post('configuration',new Uint8Array(0),configurationSizes);configurationMap(image);baseline=image;draft=image.slice();display();displayDance();status.textContent='現用RAM設定を取得。';},'取得失敗。再接続。');};
	// 未適用の候補だけを破棄し、取得済みRAM設定に戻す。本体通信・Flash書込みは行わない。
	discard.onclick=()=>{if(discard.disabled){return;}if(recovering){clear();status.textContent='編集候補を破棄しました。本体設定を再読込みしてください。';sync();return;}draft=baseline.slice();dirty=false;importFile.value='';showChanges();display();displayDance();status.textContent='未適用の編集候補を破棄しました。本体設定は変更していません。';sync();};
	layer.onchange=key.onchange=()=>{if(!key.disabled){display();}};
	function applyAction(a){const map=configurationMap(draft),i=Number(layer.value)*44+Number(key.value);if(!map.actions[i]||!validate(a,map.layers)){throw Error('Invalid action');}map.actions[i]=a;const next=draft.slice();next.set(encode(map),configurationHeader(next));configurationMap(next);draft=next;dirty=draft.some((b,i)=>b!==baseline[i]);showChanges();display();status.textContent=dirty?'編集済み（未適用）。':'変更なし。';}
	function currentAction(){return configurationMap(draft).actions[Number(layer.value)*44+Number(key.value)];}
	namedEdit.onclick=()=>{if(namedEdit.disabled){return;}try{if(fields.some((f,i)=>f.value!==String(currentAction()[i]))){status.textContent='詳細数値に未反映の編集があります。';return;}applyAction(namedAction());}catch(e){status.textContent='割当値が不正です。';}sync();};
	edit.onclick=()=>{if(edit.disabled){return;}try{if(namedAction().some((v,i)=>v!==currentAction()[i])){status.textContent='キー割当欄に未反映の編集があります。';return;}applyAction(fields.map(f=>f.valueAsNumber));}catch(e){status.textContent='割当値が不正です。';}sync();};
	function editDanceFull(remove){if(danceApply.disabled||(remove&&danceRemove.disabled)){return;}try{const map=configurationMap(draft),rows=danceRows(configurationDance(draft),map);if(dance.value!==JSON.stringify(rows,null,2)||(draft[4]===2&&extensions.value!==configurationExtensionRows(draft))){status.textContent='詳細設定JSONに未反映の編集があります。先に詳細設定を反映してください。';return;}const selected=danceBindings.find(r=>r.layer+':'+r.key===danceBinding.value);if(selected&&danceTerm.value!==String(selected.term)){status.textContent='個別判定時間に未反映の編集があります。';return;}const k=Number(danceKey.value),l=Number(danceLayer.value),count=Number(danceCount.value),term=fullTerm.valueAsNumber;if(danceKey.value!==String(k)||danceLayer.value!==String(l)||!Number.isInteger(k)||k<0||k>=map.keys||!Number.isInteger(l)||l<0||l>=map.layers){throw Error('Invalid dance target');}const index=rows.findIndex(r=>r.key===k&&r.layer===l);if(remove){if(index<0){throw Error('Invalid delete');}rows.splice(index,1);}else{if(!Number.isInteger(count)||count<1||count>3||!Number.isInteger(term)||term<0||term>65535){throw Error('Invalid dance options');}const r={key:k,layer:l,term,taps:tapEditors.slice(0,count).map(e=>e.get()),hold:holdEditor.get(),multiHolds:multiEditors.map((e,i)=>i+2<=count?e.get():null)};if(index<0){rows.push(r);}else{rows[index]=r;}}const next=configurationPack(draft[4],map,encodeDance(rows,map),configurationExtensions(draft));draft=next;dirty=draft.some((b,i)=>b!==baseline[i]);showChanges();displayDance();status.textContent=dirty?'Tap Dance割当を編集済み（未適用）。':'変更なし。';}catch(e){status.textContent='Tap Dance割当が不正です。';}sync();}
	danceApply.onclick=()=>editDanceFull(false);danceRemove.onclick=()=>editDanceFull(true);
	danceBinding.onchange=()=>{if(!danceBinding.disabled){displayDanceTerm();}};
	// 選択した既存割当の時間だけを変更し、アクションと他の設定を保持する。
	danceTimingEdit.onclick=()=>{if(danceTimingEdit.disabled){return;}try{const map=configurationMap(draft),rows=danceRows(configurationDance(draft),map),term=danceTerm.valueAsNumber;if(dance.value!==JSON.stringify(rows,null,2)||(draft[4]===2&&extensions.value!==configurationExtensionRows(draft))){status.textContent='詳細設定JSONに未反映の編集があります。先に詳細設定を反映してください。';return;}const row=rows.find(r=>r.layer+':'+r.key===danceBinding.value);if(!row||!Number.isInteger(term)||term<0||term>65535){throw Error('Invalid dance timing');}row.term=term;const next=configurationPack(draft[4],map,encodeDance(rows,map),configurationExtensions(draft));draft=next;dirty=draft.some((b,i)=>b!==baseline[i]);showChanges();displayDance();status.textContent=dirty?'Tap Dance時間を編集済み（未適用）。':'変更なし。';}catch(e){status.textContent='Tap Dance判定時間が不正です。';}sync();};
	danceEdit.onclick=()=>{if(danceEdit.disabled){return;}try{if(dance.value.length>65536){throw Error('Input too long');}const data=encodeDance(JSON.parse(dance.value),configurationMap(draft));const next=configurationPack(draft[4],configurationMap(draft),data,configurationExtensions(draft));draft=next;dirty=draft.some((b,i)=>b!==baseline[i]);showChanges();displayDance();status.textContent=dirty?'編集済み（未適用）。':'変更なし。';}catch(e){status.textContent='Tap Dance割当が不正です。';}sync();};
	extensionsEdit.onclick=()=>{if(extensionsEdit.disabled){return;}try{if(extensions.value.length>65536){throw Error('Input too long');}const next=configurationPack(2,configurationMap(draft),configurationDance(draft),configurationEncodeExtensions(extensions.value));draft=next;dirty=draft.some((b,i)=>b!==baseline[i]);showChanges();displayDance();status.textContent=dirty?'編集済み（未適用）。':'変更なし。';}catch(e){status.textContent='入力拡張割当が不正です。';}sync();};
	// 時間だけを変更し、確定済みの他の入力拡張とキーマップを保持する。
	timingEdit.onclick=()=>{if(timingEdit.disabled){return;}try{const text=configurationExtensionRows(draft);if(extensions.value!==text){status.textContent='詳細設定JSONに未反映の編集があります。先に詳細設定を反映してください。';return;}const c=JSON.parse(text);timingFields.forEach((f,i)=>{const [name,,min,max]=timingSpecs[i],n=f.valueAsNumber;if(!Number.isInteger(n)||n<min||n>max){throw Error('Invalid timing');}c[name]=n;});if(policy.value!=='hold'&&policy.value!=='tap'){throw Error('Invalid policy');}c.tapOnPress=policy.value==='tap';const next=configurationPack(2,configurationMap(draft),configurationDance(draft),configurationEncodeExtensions(JSON.stringify(c)));draft=next;dirty=draft.some((b,i)=>b!==baseline[i]);showChanges();displayDance();status.textContent=dirty?'入力時間を編集済み（未適用）。':'変更なし。';}catch(e){status.textContent='入力時間が不正です。';}sync();};
	// 変換済みKCHIをRAM編集候補としてのみ受け付け、予約と物理承認は既存経路を使用する。
	importButton.onclick=async()=>{
		if(importButton.disabled){return;}
		const file=importFile.files&&importFile.files[0];if(!file||!configurationSizes.includes(file.size)||(draft[4]===1&&file.size!==1952)){status.textContent='SS44用KCHIを選択。';return;}
		const c=new AbortController();controller=c;busy=true;sync();
		const size=file.size,image=new Uint8Array(size);let reader=null,kept=false;
		const cancel=()=>{if(reader){reader.cancel().catch(()=>{});}};
		c.signal.addEventListener('abort',cancel,{once:true});
		try{
			reader=file.stream().getReader();let offset=0;
			for(;;){const {value,done}=await reader.read();if(!active||c.signal.aborted){throw Error('Import closed');}if(done){break;}if(!(value instanceof Uint8Array)||value.length>size-offset){throw Error('Invalid KCHI length');}image.set(value,offset);offset+=value.length;}
			if(offset!==size){throw Error('Invalid KCHI length');}
			const map=configurationMap(image);
			draft=draft[4]===2&&image[4]===1?configurationPack(2,map,configurationDance(image),configurationExtensions(draft)):image;
			kept=draft===image;dirty=draft.some((b,i)=>b!==baseline[i]);showChanges();display();displayDance();status.textContent=dirty?'KCHI読込み済み（未適用）。':'変更なし。';
		}catch(e){cancel();if(active){status.textContent='KCHIが不正です。';}}
		finally{c.signal.removeEventListener('abort',cancel);if(reader){reader.releaseLock();}if(!kept){image.fill(0);}controller=null;busy=false;importFile.value='';sync();}
	};
	prepare.onclick=()=>{if(prepare.disabled){return;}return run(async()=>{const id=await configurationPrepare(post,baseline,draft);if(!id.some(Boolean)){throw Error('Invalid reservation');}reservation=id;status.textContent='予約済み。30秒以内に新規物理承認しRAM適用。';},()=>{recovering=true;status.textContent='予約失敗。編集候補を保持しています。現用設定を再読込みして照合してください。';});};
	function saveResult(code){if(code===1){confirmed=true;status.textContent='保存処理中。結果を確認してください。';return;}reservation=null;saving=confirmed=false;if(code===2||code===3){status.textContent=code===2?'Flash保存完了。':'保存済み（変更なし）。';}else{clear();status.textContent=code===9?'保存競合。確定履歴・保護・容量を確認してください。容量不足の場合、未保存のRAM変更を失うことに注意し、確定済みRAM設定に戻してから不要な未保護履歴を明示削除してください。':'保存未完了・不明 ('+code+')。再送せず本体を確認。';}}
	save.onclick=()=>{if(save.disabled){return;}return run(async()=>{const id=await post('history-save-prepare-edit',baseline,8);if(!id.some(Boolean)){throw Error('Invalid reservation');}reservation=id;saving=true;status.textContent='保存予約済み。30秒以内に新規物理承認。';},()=>{recovering='save-prepare';status.textContent='保存予約失敗。現用RAM設定を保持しています。予約結果不明のため、再読込みが成功するまで再予約しないでください。';});};
	function saveUnknown(){confirmed=true;status.textContent='保存結果不明。確定・取消を再送せず、結果を確認してください。確認できない場合は再入場してください。';}
	check.onclick=()=>{if(check.disabled){return;}return run(async()=>saveResult(configurationHistoryResult(await post('history-status',reservation,1))),saveUnknown);};
	commit.onclick=()=>{if(commit.disabled||!reservation){return;}return run(async()=>{if(saving){saveResult(configurationHistoryResult(await post('history-commit',reservation,1)));return;}const id=reservation;reservation=null;await post('configuration-commit',id,0);const actual=await post('configuration',new Uint8Array(0),draft.length);configurationMap(actual);if(actual.some((b,i)=>b!==draft[i])){throw Error('Readback mismatch');}baseline=actual;draft=actual.slice();dirty=false;showChanges();display();displayDance();status.textContent='RAM適用・読戻し一致。Flashには保存していません。';},saving?saveUnknown:()=>{recovering='commit';status.textContent='適用結果未確認。候補を保持し、再送せず現用RAM設定を再読込みしてください。';});};
	cancel.onclick=()=>{if(cancel.disabled||!reservation){return;}return run(async()=>{await post(saving?'history-cancel':'configuration-cancel',reservation,0);reservation=null;saving=confirmed=false;status.textContent='予約を取消しました。';},saving?saveUnknown:()=>{reservation=null;recovering=true;status.textContent='取消結果未確認。候補を保持し、再送せず現用RAM設定を再読込みしてください。';});};
	history.onclick=()=>{if(history.disabled){return;}return run(async()=>{await post('ui-close',new Uint8Array(0),0);active=false;clear();root.replaceChildren();location.assign('/history');},'切替失敗。再入場してください。');};
	const row=el('div'),layerLabel=labeled('Layer ID',layer),keyLabel=labeled('Key ID',key),inputPage=el('section'),inputUnavailable=el('p');inputPage.append(inputUnavailable,extPanel);row.append(layerLabel,keyLabel,keyLayout,inputPage);const values=el('div');values.append(named,el('p','詳細数値入力（上級者向け。Flags: 0=通常、1=Dual、2=透過。下の編集反映ボタンを使用）'));fields.forEach((f,i)=>values.append(labeled(['HID Usage','Modifier mask','Target layer','Flags'][i],f)));
	const danceHeading=el('h3','Tap Dance'),importHeading=el('h3','Vial移行済みKCHI'),importDescription=el('p','変換済みKCHI。');
	// 編集区分の切替は表示だけを変更し、編集候補・予約・保存状態は共有する。
	const intro=el('div'),navigation=el('nav'),summary=el('p'),sections=new Map();navigation.setAttribute('class','manager-navigation');navigation.setAttribute('aria-label','設定区分');summary.setAttribute('class','manager-state');let selectedSection='keymap';
	for(const [id,label] of [['keymap','キーマップ'],['input','入力時間・拡張'],['dance','Tap Dance'],['import','インポート']]){const b=el('button',label);b.type='button';b.onclick=()=>{if(!active){return;}selectedSection=id;syncNavigation();};sections.set(id,b);navigation.append(b);}
	function syncNavigation(){const showKey=selectedSection==='keymap',showInput=selectedSection==='input';row.hidden=!showKey&&!showInput;for(const e of [layerLabel,keyLabel,keyLayout,values,edit]){e.hidden=!showKey;}inputPage.hidden=!showInput;inputUnavailable.hidden=!extPanel.hidden;inputUnavailable.textContent=draft?'この設定形式は入力拡張に対応していません。':'現用設定を読み込んでください。';for(const e of [danceHeading,danceTiming,dance,danceEdit]){e.hidden=selectedSection!=='dance';}for(const e of [importHeading,importDescription,importFile,importButton]){e.hidden=selectedSection!=='import';}for(const [id,b] of sections){b.disabled=!active;b.setAttribute('aria-pressed',String(id===selectedSection));}summary.textContent=!active?'操作終了':busy?'通信中':reservation?(saving?(confirmed?'Flash保存結果の確認が必要':'Flash保存予約中'):'RAM適用予約中'):!draft?'現用設定未取得':recovering?'操作結果未確認：現用RAMとの再照合が必要':dirty?'RAM未適用の編集候補あり':'取得したRAM設定と候補が一致（Flash保存状態は別）';}
	intro.append(el('p','RAM適用・明示保存。編集区分を切り替えても候補と予約は保持します。履歴枠や容量が不足する場合は、編集前に履歴・プロファイル画面で確認し、不要な未保護履歴を明示削除してください。'),navigation,summary,discard);
	root.replaceChildren(el('h2','SS44 キーマップ編集'),intro,read,row,values,edit,danceHeading,danceTiming,dance,danceEdit,el('h3','変更一覧'),changes,prepare,commit,cancel,status,save,check,importHeading,importDescription,importFile,importButton,history);setNamed([0,0,0,0]);showDanceFull();displayLayout(null);sync();
	return {clear(){active=false;if(controller){controller.abort();}clear();root.replaceChildren();sync();}};
}
