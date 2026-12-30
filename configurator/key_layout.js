// SS44の公開keyboard.jsonとboard.hppに基づく座標。左側は列順を反転し、IDは行優先のまま保持する。
function ss44Positions(){
 const positions=[];
 for(let row=0;row<3;row++){
  for(let col=0;col<6;col++){const x=5-col,y=row+(col===5?.5:col===0?.25:0);positions.push({id:row*6+col,x,y});}
  for(let col=0;col<6;col++){const x=8+col,y=row+(col===5?.5:col===0?.25:0);positions.push({id:22+row*6+col,x,y});}
 }
 for(let col=0;col<4;col++){const y=3+(col===0?.5:col===1?.25:0);positions.push({id:18+col,x:6.5-col,y});positions.push({id:40+col,x:7.5+col,y});}
 return positions.sort((a,b)=>Math.floor(a.y)-Math.floor(b.y)||a.x-b.x);
}
function hasPhysicalLayout(model){
 return model.keys===44&&(model.board===0x53533434&&model.layers===5||model.board===0x46473136&&(model.layers===1||model.layers===5));
}
// SSS44のSW1〜22のピッチは16.5 mm。キー面は左がRear、右がFront。分割間隔は表示用。
function sss44Positions(){
 return ss44Positions().map(p=>{
  if(p.id%22>=18)return {...p,x:p.x-.5};
  return p;
 });
}
// 配置は表示用に限定する。ID・寸法・座標・重なりを検査し、設定画像や通信アドレスは変更しない。
function parseKeyLayout(data,model){
 const object=(v,fields)=>v!==null&&typeof v==='object'&&!Array.isArray(v)&&Object.keys(v).every(k=>fields.includes(k));
 if(!object(data,['version','board','keys','layers','positions'])||data.version!==1||!model||!Number.isInteger(data.board)||data.board<1||data.board>0xffffffff||data.board!==model.board||data.keys!==model.keys||data.layers!==model.layers||!Number.isInteger(data.keys)||data.keys<1||data.keys>256||!Number.isInteger(data.layers)||data.layers<1||data.layers>32||!Array.isArray(data.positions)||data.positions.length!==data.keys)throw Error('配置の形式・機種ID・寸法が一致しません。');
 const positions=[],ids=new Set(),quarter=v=>typeof v==='number'&&Number.isInteger(v*4);
 for(const p of data.positions){
  if(!object(p,['id','x','y','w','h']))throw Error('不正なキー配置です。');
  const {id,x,y}=p,w=p.w===undefined?1:p.w,h=p.h===undefined?1:p.h;
  if(!Number.isInteger(id)||id<0||id>=data.keys||ids.has(id)||![x,y,w,h].every(quarter)||x<0||y<0||w<.25||h<.25||x+w>64||y+h>32)throw Error('キーIDまたは配置座標が不正です。');
  if(positions.some(q=>x<q.x+q.w&&q.x<x+w&&y<q.y+q.h&&q.y<y+h))throw Error('キーの配置が重複しています。');
  ids.add(id);positions.push({id,x,y,w,h});
 }
 positions.sort((a,b)=>a.y-b.y||a.x-b.x||a.id-b.id);
 return {board:data.board,keys:data.keys,layers:data.layers,positions,cols:Math.max(...positions.map(p=>(p.x+p.w)*4)),rows:Math.max(...positions.map(p=>(p.y+p.h)*4))};
}
let customKeyLayout=null,layoutLoadGeneration=0;
function resetCustomKeyLayout(){++layoutLoadGeneration;customKeyLayout=null;$('layout-file').value='';$('layout-status').textContent='';}
function bindKeyLayoutImport(getModel,render,isBusy=()=>false){
 $('layout-file').addEventListener('change',async()=>{
  const generation=++layoutLoadGeneration,m=getModel(),file=$('layout-file').files[0];
  if(!m||isBusy())return;
  customKeyLayout=null;render();$('layout-status').textContent='';
  if(!file)return;
  try{
   if(file.size>65536)throw Error('配置ファイルは64KiB以下にしてください。');
   const data=JSON.parse(await file.text());
   if(generation!==layoutLoadGeneration||getModel()!==m||isBusy())return;
   customKeyLayout=parseKeyLayout(data,m);$('layout-mode').value='physical';render();$('layout-status').textContent='配置を読み込みました（表示専用）。';
  }catch(e){if(generation===layoutLoadGeneration&&getModel()===m&&!isBusy())$('layout-status').textContent='配置の読み込み失敗: '+e.message;}
 });
 $('layout-reset').addEventListener('click',()=>{if(!getModel()||isBusy())return;resetCustomKeyLayout();render();});
}
function renderKeyLayout(model,layer,selected,label,onSelect,disabled=false){
 const keys=$('keys'),custom=customKeyLayout&&customKeyLayout.board===model.board&&customKeyLayout.keys===model.keys&&customKeyLayout.layers===model.layers?customKeyLayout:null,builtin=hasPhysicalLayout(model),supported=!!custom||builtin,physical=supported&&$('layout-mode').value==='physical';
 const fg16=model.board===0x46473136;
 $('layout-control').hidden=!supported;$('layout-note').textContent=physical?(custom?'読み込んだ物理配置。番号はキーIDです。':fg16?'SSS44（FG16）のキー面。番号は物理キーIDです。':'SS44の物理配置（上面視）。番号はキーIDです。'):(fg16||model.board===0x53533434)&&!supported?(fg16?'SSS44':'SS44')+'の寸法と一致しないため、キーID順で表示します。':'キーID順で表示します。';
 keys.replaceChildren();keys.classList.toggle('ss44-layout',physical&&!custom);keys.classList.toggle('custom-layout',physical&&!!custom);keys.style.gridTemplateColumns=physical&&custom?'repeat('+custom.cols+',minmax(15px,1fr))':'';keys.style.gridTemplateRows=physical&&custom?'repeat('+custom.rows+',15px)':'';keys.style.minWidth=physical&&custom?(custom.cols*15)+'px':'';const offset=layer*model.keys;
 const positions=physical?(custom?custom.positions:fg16?sss44Positions():ss44Positions()):Array.from({length:model.keys},(_,id)=>({id}));
 for(const p of positions){const k=p.id,b=document.createElement('button');b.type='button';b.disabled=disabled;b.dataset.keyId=String(k);b.textContent=k+' · '+label(model.actions[offset+k]);b.setAttribute('aria-pressed',String(k===selected));if(physical){b.style.gridColumn=(p.x*4+1)+' / span '+((p.w||1)*4);b.style.gridRow=(p.y*4+1)+' / span '+((p.h||1)*4);}b.addEventListener('click',()=>{onSelect(k);const next=keys.querySelector('[data-key-id="'+k+'"]');if(next)next.focus();});keys.append(b);}
}
