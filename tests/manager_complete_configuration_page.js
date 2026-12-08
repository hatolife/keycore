'use strict';
// KCHI v2の実配信スクリプトを使い、全入力設定の分割予約・編集・読戻しを確認する。
const assert=require('node:assert/strict'),fs=require('node:fs'),vm=require('node:vm'),crypto=require('node:crypto');
async function main(){
	const generated=fs.readFileSync('keycore/include/keycore/manager_configuration_ui_generated.hpp','utf8'),script=generated.match(/<script>([\s\S]*?)<\/script>/)[1];
	assert.ok(generated.includes('hash[]="'+crypto.createHash('sha256').update(script).digest('base64')+'"'));
	const node=tag=>({tag,textContent:'',children:[],value:'',disabled:false,get valueAsNumber(){return this.value===''?NaN:Number(this.value);},append(...items){if(tag==='select'&&!this.children.length)this.value=items[0].value;this.children.push(...items);},replaceChildren(...items){this.children=items;},setAttribute(){}});
	const root=node('main'),token='0123456789abcdef0123456789abcdef',calls=[];
	const document={hidden:false,createElement:node,getElementById:()=>root,querySelector:()=>({content:token}),addEventListener(){}};root.ownerDocument=document;
	let current,base=null,pending=null,approved=false,lost=false;
	const baseId=Uint8Array.of(1,0,0,0,0,0,0,0),id=Uint8Array.of(2,0,0,0,0,0,0,0);
	const ctx=vm.createContext({document,window:{addEventListener(){}},location:{protocol:'http:'},Uint8Array,DataView,AbortController,setTimeout,clearTimeout,fetch:async(path,o)=>{
		const op=path.split('/').pop();calls.push(op);assert.equal(o.headers['X-KeyCore-CSRF'],token);let result=new Uint8Array(0),status=200;
		if(op==='configuration'){result=current.slice();}
		else if(op==='configuration-prepare-base'){assert.equal(o.body.length,3072);assert.deepEqual(o.body,current);base=o.body.slice();result=baseId;}
		else if(op==='configuration-prepare-candidate'){assert.deepEqual(o.body.slice(0,8),baseId);assert.equal(o.body.length,3080);assert.deepEqual(base,current);pending=o.body.slice(8);base=null;result=id;}
		else if(op==='configuration-commit'){assert.deepEqual(o.body,id);if(!approved)status=403;else current=pending;approved=false;pending=null;if(lost)throw Error('lost');}
		else if(op==='configuration-cancel'){assert.deepEqual(o.body,id);pending=null;}
		else if(op==='history-save-prepare-edit'){assert.deepEqual(o.body,current);result=id;}
		else if(op==='history-commit'){assert(approved);approved=false;result=Uint8Array.of(2);}
		else assert.fail(path);
		return new Response(result,{status,headers:{'Content-Type':'application/octet-stream','Content-Length':String(result.length)}});
	}});
	vm.runInContext(script,ctx);
	const legacy=vm.runInContext('configurationPack(1,{board:0x53533434,keys:44,layers:5,actions:Array.from({length:220},()=>[0,0,0,0])},encodeDance([],{board:0x53533434,keys:44,layers:5}),new Uint8Array(0))',ctx);
	ctx.legacy=legacy;current=vm.runInContext('configurationPack(2,configurationMap(legacy),configurationDance(legacy),new Uint8Array(0))',ctx);
	const [,,read,row,values,edit,,,dance,danceEdit,,changes,prepare,commit,cancel,status,save,,,,importFile,importButton]=root.children;
	const extPanel=row.children[3],timing=extPanel.children[0],advanced=extPanel.children[1],extensions=advanced.children[2],extEdit=advanced.children[3];
	const [term,debounce,combo]=timing.children.slice(3,6).map(r=>r.children[0].children[0]),policy=timing.children[6].children[0],timingEdit=timing.children[7];
	const keyLayout=row.children[2],keyButtons=keyLayout.children[2].children.flatMap(half=>half.children.slice(1).flatMap(line=>line.children));
	assert.equal(keyButtons.length,44);assert.ok(keyButtons.every(b=>b.disabled));
	await read.onclick();assert.ok(keyButtons.every(b=>!b.disabled));keyButtons[0].onclick();assert.equal(row.children[1].children[0].value,'5');row.children[1].children[0].value='0';row.children[1].children[0].onchange();assert.equal(extPanel.hidden,false);assert.match(status.textContent,/現用RAM設定を取得/);
	const named=values.children[0],kind=named.children[2].children[0],usage=named.children[3].children[0],target=named.children[4].children[0],mods=named.children[5].children.map(l=>l.children[0]),namedEdit=named.children[6],raw=values.children.slice(2).map(l=>l.children[0]);
	const setNamed=(type,u,l,mask)=>{kind.value=type;usage.value=String(u);target.value=String(l);mods.forEach((m,i)=>m.checked=!!(mask&(1<<i)));kind.onchange();};
	const namedCalls=calls.length;
	for(const [type,u,l,mask,expected] of [['normal',223,1,129,[223,129,0,0]],['normal',0,1,2,[0,2,0,0]],['modtap',4,1,4,[4,4,0,1]],['layertap',5,3,255,[5,0,3,1]],['layer',5,4,255,[0,0,4,0]],['transparent',5,4,255,[0,0,0,2]]]){
		setNamed(type,u,l,mask);namedEdit.onclick();assert.deepEqual(raw.map(f=>Number(f.value)),expected);assert.equal(calls.length,namedCalls);assert.equal(prepare.disabled,false);
	}
	setNamed('modtap',0,1,0);namedEdit.onclick();assert.match(status.textContent,/不正/);assert.deepEqual(raw.map(f=>Number(f.value)),[0,0,0,2]);
	setNamed('normal',4,1,0);raw[0].value='5';namedEdit.onclick();assert.match(status.textContent,/詳細数値に未反映/);raw[0].value='0';edit.onclick();assert.match(status.textContent,/キー割当欄に未反映/);
	setNamed('modtap',4,1,4);namedEdit.onclick();await prepare.onclick();assert.equal(namedEdit.disabled,true);assert.equal(kind.disabled,true);assert.deepEqual(Array.from(pending.slice(36,40)),[4,4,0,1]);const namedPending=pending.slice();setNamed('normal',5,1,0);namedEdit.onclick();assert.deepEqual(pending,namedPending);approved=true;await commit.onclick();assert.equal(kind.value,'modtap');assert.equal(usage.value,'4');assert.equal(mods[2].checked,true);
	setNamed('normal',0,1,0);namedEdit.onclick();await prepare.onclick();approved=true;await commit.onclick();assert.equal(prepare.disabled,true);assert.equal(kind.value,'normal');assert.equal(usage.value,'0');
	assert.deepEqual([term.value,debounce.value,combo.value],['0','0','30']);assert.equal(timingEdit.disabled,false);assert.equal(policy.value,'hold');
	const beforeCalls=calls.length;
	for(const [f,invalid] of [[term,''],[term,'-1'],[term,'1.5'],[term,'10001'],[debounce,'101'],[combo,'0'],[combo,'101']]){const old=f.value;f.value=invalid;timingEdit.onclick();assert.match(status.textContent,/入力時間が不正/);assert.equal(prepare.disabled,true);f.value=old;}
	timingEdit.onclick();assert.equal(prepare.disabled,true);assert.equal(calls.length,beforeCalls);
	extensions.value+=' ';term.value='450';timingEdit.onclick();assert.match(status.textContent,/未反映/);assert.equal(prepare.disabled,true);extEdit.onclick();assert.equal(term.value,'0');
	const c=JSON.parse(extensions.value);c.triggers=[{key:20,mods:2,layer:0,timeout:1000}];extensions.value=JSON.stringify(c);extEdit.onclick();assert.match(status.textContent,/不正/);assert.equal(prepare.disabled,true);
	c.triggers[0].key=30;c.tappingTerm=240;c.debounceMs=5;extensions.value=JSON.stringify(c);extEdit.onclick();assert.equal(changes.children.length,1);
	await prepare.onclick();assert.ok(keyButtons.every(b=>b.disabled));keyButtons[0].onclick();assert.equal(row.children[1].children[0].value,'0');assert.deepEqual(calls.slice(-2),['configuration-prepare-base','configuration-prepare-candidate']);assert.equal(new DataView(pending.buffer).getUint32(16,true),32);
	approved=true;await commit.onclick();assert.match(status.textContent,/RAM適用・読戻し一致/);assert.equal(JSON.parse(extensions.value).triggers[0].key,30);assert.equal(JSON.parse(extensions.value).tappingTerm,240);assert.equal(JSON.parse(extensions.value).debounceMs,5);
	assert.deepEqual([term.value,debounce.value,combo.value],['240','5','30']);
	const oldConfig=JSON.parse(extensions.value),oldCalls=calls.length;
	term.value='450';debounce.value='7';combo.value='55';policy.value='tap';timingEdit.onclick();assert.match(status.textContent,/入力時間を編集済み/);assert.equal(calls.length,oldCalls);assert.deepEqual(JSON.parse(extensions.value),{...oldConfig,tappingTerm:450,debounceMs:7,comboTerm:55,tapOnPress:true});
	await prepare.onclick();assert.equal(timingEdit.disabled,true);assert.equal(term.disabled,true);assert.equal(policy.disabled,true);const reserved=pending.slice();term.value='1000';timingEdit.onclick();assert.deepEqual(pending,reserved);approved=true;await commit.onclick();assert.deepEqual([term.value,debounce.value,combo.value],['450','7','55']);assert.equal(policy.value,'tap');
	term.value='0';debounce.value='0';combo.value='30';policy.value='hold';timingEdit.onclick();await prepare.onclick();approved=true;await commit.onclick();assert.deepEqual([term.value,debounce.value,combo.value],['0','0','30']);assert.equal(JSON.parse(extensions.value).triggers[0].key,30);assert.equal(policy.value,'hold');assert.equal(JSON.parse(extensions.value).tapOnPress,undefined);
	term.value='450';debounce.value='7';combo.value='55';policy.value='tap';timingEdit.onclick();await prepare.onclick();approved=true;await commit.onclick();
	const ext=current.slice(24+896+16,24+896+16+32);
	const binding={key:1,layer:0,term:180,taps:[[4,0,0,0]],hold:[0,0,0,0],multiHolds:[null,null]};dance.value=JSON.stringify([binding]);danceEdit.onclick();await prepare.onclick();assert.equal(new DataView(pending.buffer).getUint32(12,true),48);assert.deepEqual(pending.slice(24+896+48,24+896+48+32),ext);approved=true;await commit.onclick();
	const [,,bindingSelect,termInput,termEdit]=root.children[7].children;const selected=bindingSelect.children[0].children[0],danceTerm=termInput.children[0];
	assert.equal(selected.value,'0:1');assert.equal(danceTerm.value,'180');assert.equal(termEdit.disabled,false);
	const callsBeforeTerm=calls.length;for(const value of ['','-1','1.5','65536']){danceTerm.value=value;termEdit.onclick();assert.match(status.textContent,/判定時間が不正/);assert.equal(prepare.disabled,true);}
	dance.value+=' ';danceTerm.value='250';termEdit.onclick();assert.match(status.textContent,/未反映/);danceEdit.onclick();assert.equal(danceTerm.value,'180');
	extensions.value+=' ';danceTerm.value='250';termEdit.onclick();assert.match(status.textContent,/未反映/);extEdit.onclick();assert.equal(danceTerm.value,'180');
	danceTerm.value='250';termEdit.onclick();assert.equal(calls.length,callsBeforeTerm);assert.deepEqual(JSON.parse(dance.value),[{...binding,term:250}]);await prepare.onclick();assert.equal(termEdit.disabled,true);assert.equal(danceTerm.disabled,true);const termPending=pending.slice();danceTerm.value='100';termEdit.onclick();assert.deepEqual(pending,termPending);assert.deepEqual(pending.slice(24+896+48,24+896+48+32),ext);approved=true;await commit.onclick();assert.equal(danceTerm.value,'250');
	danceTerm.value='0';termEdit.onclick();await prepare.onclick();approved=true;await commit.onclick();assert.equal(danceTerm.value,'0');assert.deepEqual(JSON.parse(dance.value),[{...binding,term:0}]);
	const field=values.children[2].children[0];field.value='4';edit.onclick();await prepare.onclick();assert.equal(pending[36],4);assert.deepEqual(pending.slice(24+896+48,24+896+48+32),ext);await cancel.onclick();
	// 旧Vial画像を読み込んでも現用拡張設定は失わない。
	importFile.files=[{size:legacy.length,arrayBuffer:async()=>legacy.buffer}];await importButton.onclick();await prepare.onclick();assert.equal(new DataView(pending.buffer).getUint32(12,true),16);assert.deepEqual(pending.slice(24+896+16,24+896+16+32),ext);approved=true;await commit.onclick();
	await save.onclick();approved=true;await commit.onclick();assert.match(status.textContent,/Flash保存完了/);
	field.value='5';edit.onclick();await prepare.onclick();approved=true;lost=true;await commit.onclick();assert.match(status.textContent,/適用結果未確認/);assert.equal(commit.disabled,true);await read.onclick();assert.equal(field.value,'5');
	current=legacy;await read.onclick();assert.equal(extPanel.hidden,true);assert.equal(timingEdit.disabled,true);assert.equal(term.disabled,true);assert.equal(term.value,'');const legacyCalls=calls.length;term.value='500';timingEdit.onclick();assert.equal(calls.length,legacyCalls);assert.equal(prepare.disabled,true);
	console.log('Manager KCHI v2 configuration page PASS');
}
main().catch(e=>{console.error(e);process.exitCode=1;});
