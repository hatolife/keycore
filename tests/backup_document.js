const assert=require('node:assert/strict');
const fs=require('node:fs'), path=require('node:path'), vm=require('node:vm');
const root=path.join(__dirname,'..','configurator');
const {backup,encodeKeymap}=vm.runInThisContext(['kckm.js','backup_document.js'].map(p=>fs.readFileSync(path.join(root,p),'utf8')).join('\n')+'\n;({backup:RecoveryBackup,encodeKeymap:encode});');
const pack=value=>new TextEncoder().encode(JSON.stringify(value));
const read=value=>backup.decode(pack(value));
const DATE='2026-12-03T00:00:00Z';
const TIMES=['created_at','registered_at','first_seen_at','last_verified_at','replaced_at','deleted_at','last_used_at'];
const firstId='0'.repeat(31)+'1', secondId='0'.repeat(31)+'2';
// Python struct/zlibで独立生成したKCKM v1試験画像。
const image1='S0NLTQEBAgAHAAAABAAAAAUAAAAZllLf';
const image2='S0NLTQEBAgAHAAAACAAAAAUAAABWg/2I';
const otherBoard='S0NLTQEBAgAIAAAACAAAAAUAAAAnHGn6';
const badAction='S0NLTQEBAgAHAAAAAQAAAAUAAAB9mLKX';
const zeroBoard='S0NLTQEBAgAAAAAABAAAAAUAAACWf8qr';
const revision=(id,image)=>({id,name:'試験',comment:'確認用',saved_at:DATE,protected:false,image});
const history=()=>({version:1,active:1,next_id:3,items:[revision(1,image1),revision(2,image2)]});
const item=(id,version=3)=>({id,kind:'fido2-discoverable',device:'device',service:'Example',rp_id:'example.invalid',account:'user',comment:'試験🦜',source:'device',presence:'present',pin_configured:null,recovery:'pending',times:Object.fromEntries(TIMES.map(k=>[k,k==='created_at'?{value:'2024-02-29',precision:'day',source:'user',confidence:'reported'}:null])),...(version>=2?{display_label:'label'}:{})});
const inventory=(version=3)=>({version,items:[item(firstId,version),item(secondId,version)],...(version===3?{replacements:{[firstId]:secondId}}:{})});
const document=()=>({version:1,sections:{keyboard:history(),inventory:inventory()}});
const reject=change=>{const doc=document();change(doc);assert.throws(()=>read(doc));};
const decoded=read(document());
assert.equal(decoded.sections.keyboard.items.length,2);assert.equal(decoded.sections.inventory.items[0].comment,'試験🦜');
assert(Object.isFrozen(decoded)&&Object.isFrozen(decoded.sections.inventory.items[0].times));
assert.deepEqual(Object.keys(backup.decode(backup.select(decoded,['inventory'])).sections),['inventory']);
assert.deepEqual(Object.keys(backup.decode(backup.select(decoded,['keyboard','inventory'])).sections),['keyboard','inventory']);
for(const kinds of [[],['revision'],['inventory','inventory'],['unknown'],[{}],null]){assert.throws(()=>backup.select(decoded,kinds));}
assert.throws(()=>backup.select(document(),['inventory']));
for(const version of [1,2,3]){assert.equal(read({version:1,sections:{inventory:inventory(version)}}).sections.inventory.version,version);}
assert.equal(read({version:1,sections:{inventory:{version:3,items:[],replacements:{}}}}).sections.inventory.items.length,0);
const single=history();single.items.pop();single.next_id=2;
assert.equal(read({version:1,sections:{revision:single}}).sections.revision.items.length,1);
assert.equal(backup.keymap(image1).board,7);assert.equal(backup.keymap(image2).actions[0][0],8);
for(const change of [
 d=>d.version=true,d=>d.version=2,d=>d.extra=true,d=>d.sections={},d=>d.sections.owner={},d=>d.sections.revision=single,
 d=>{delete d.sections.keyboard;d.sections.revision=history();},d=>d.sections.keyboard.items=[],d=>d.sections.keyboard.items.push(...Array.from({length:4},(_,i)=>revision(3+i,image1))),
 d=>d.sections.keyboard.active=7,d=>d.sections.keyboard.next_id=2,d=>d.sections.keyboard.items[1].id=1,d=>d.sections.keyboard.items[1].id=0,d=>d.sections.keyboard.items[1].id=2**53,
 d=>d.sections.keyboard.items[1].image=image1,d=>d.sections.keyboard.items[1].image=otherBoard,d=>d.sections.keyboard.items[1].image=badAction,d=>d.sections.keyboard.items[1].image=zeroBoard,
 d=>d.sections.keyboard.items[1].image=image2.slice(0,-1)+'=',d=>d.sections.keyboard.items[1].image=image2.slice(0,-4)+'AAAA',d=>d.sections.keyboard.items[1].image='!',d=>d.sections.keyboard.items[0].secret='test',
 d=>d.sections.keyboard.items[0].protected=1,d=>d.sections.keyboard.items[0].name='　',d=>d.sections.keyboard.items[0].comment='x\u0000',d=>d.sections.keyboard.items[0].saved_at='2026-02-29T00:00:00Z',d=>d.sections.keyboard.items[0].saved_at='2026-12-03T24:00:00Z',
 d=>d.sections.inventory.version=4,d=>d.sections.inventory.items[0].id=secondId,d=>d.sections.inventory.items[0].id=firstId.toUpperCase()+'\n',d=>d.sections.inventory.items[0].kind='password',d=>d.sections.inventory.items[0].seed='test',
 d=>d.sections.inventory.items[0].device='　',d=>d.sections.inventory.items[0].account='x'.repeat(257),d=>d.sections.inventory.items[0].comment='\ud800',d=>d.sections.inventory.items[0].comment='\n',
 d=>d.sections.inventory.items[0].source='unknown',d=>d.sections.inventory.items[0].presence='yes',d=>d.sections.inventory.items[0].recovery='done',d=>d.sections.inventory.items[0].pin_configured=true,
 d=>d.sections.inventory.items[0].kind='totp',d=>d.sections.inventory.items[0].times.created_at.value='2023-02-29',d=>d.sections.inventory.items[0].times.created_at.value='0000-01-01',d=>d.sections.inventory.items[0].times.created_at.precision='second',
 d=>d.sections.inventory.items[0].times.created_at.confidence='certain',d=>d.sections.inventory.items[0].times.unknown=null,d=>d.sections.inventory.replacements[secondId]=firstId,d=>d.sections.inventory.replacements[firstId]=firstId,
 d=>d.sections.inventory.replacements[firstId]='f'.repeat(32),d=>d.sections.inventory.items[1].account='different',d=>d.sections.inventory.items[1].rp_id='other.invalid',d=>d.sections.inventory.items[1].account=d.sections.inventory.items[0].account=''
]){reject(change);}
const raw=JSON.stringify(document());
for(const text of [raw.replace('"version":1','"version":1,"version":1'),raw.replace('"version":1','"version":1,"versi\\u006fn":1'),raw.replace('"version":1','"version":1.0'),raw.replace('"version":1','"version":1e0'),raw.replace('"next_id":3','"next_id":9007199254740993'),raw.replace('"next_id":3','"next_id":3.5'),raw.replace('"sections":','"__proto__":{},"sections":'),raw+',',raw+'\u0000','\ufeff'+raw,'['.repeat(33)+'0'+']'.repeat(33)]){assert.throws(()=>backup.decode(new TextEncoder().encode(text)));}
assert.throws(()=>backup.decode(new Uint8Array([0xff])));assert.throws(()=>backup.decode(new Uint8Array(backup.MAX_BYTES+1)));assert.throws(()=>backup.decode('not bytes'));
const max=history();max.items=[revision(1,Buffer.from(encodeKeymap({keys:256,layers:32,board:7,actions:Array.from({length:8192},()=>[4,0,0,0])})).toString('base64'))];max.next_id=2;
assert.equal(backup.keymap(read({version:1,sections:{keyboard:max}}).sections.keyboard.items[0].image).actions.length,8192);
const huge=inventory(1);huge.items=Array.from({length:1025},(_,i)=>item(i.toString(16).padStart(32,'0'),1));assert.throws(()=>read({version:1,sections:{inventory:huge}}));
huge.items.pop();assert.equal(read({version:1,sections:{inventory:huge}}).sections.inventory.items.length,1024);
console.log('Backup document PASS');
