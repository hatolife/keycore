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
function hasPhysicalLayout(model){return model.board===0x53533434&&model.keys===44&&model.layers===5;}
function renderKeyLayout(model,layer,selected,label,onSelect,disabled=false){
 const keys=$('keys'),supported=hasPhysicalLayout(model),physical=supported&&$('layout-mode').value==='physical';
 $('layout-control').hidden=!supported;$('layout-note').textContent=physical?'SS44の物理配置（上面視）。番号はキーIDです。':model.board===0x53533434&&!supported?'SS44の寸法と一致しないため、キーID順で表示します。':'キーID順で表示します。';
 keys.replaceChildren();keys.classList.toggle('ss44-layout',physical);const offset=layer*model.keys;
 const positions=physical?ss44Positions():Array.from({length:model.keys},(_,id)=>({id}));
 for(const p of positions){const k=p.id,b=document.createElement('button');b.type='button';b.disabled=disabled;b.dataset.keyId=String(k);b.textContent=k+' · '+label(model.actions[offset+k]);b.setAttribute('aria-pressed',String(k===selected));if(physical){b.style.gridColumn=(p.x*4+1)+' / span 4';b.style.gridRow=(p.y*4+1)+' / span 4';}b.addEventListener('click',()=>{onSelect(k);keys.querySelector('[data-key-id="'+k+'"]').focus();});keys.append(b);}
}
