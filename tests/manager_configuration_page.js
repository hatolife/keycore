'use strict';
// 生成されたスクリプトをそのまま実行し、物理承認付きRAM編集の画面遷移を模擬する。
const assert=require('node:assert/strict');
const {readFileSync}=require('node:fs');
const {createHash}=require('node:crypto');
const vm=require('node:vm');
async function main(){
	const generated=readFileSync('keycore/include/keycore/manager_configuration_ui_generated.hpp','utf8');
	const script=generated.match(/<script>([\s\S]*?)<\/script>/)[1];
	assert.equal(generated.match(/hash\[\]="([^"]+)"/)[1],createHash('sha256').update(script).digest('base64'));
	const node=tag=>({tag,textContent:'',children:[],value:'',disabled:false,get valueAsNumber(){return this.value===''?NaN:Number(this.value);},append(...items){if(tag==='select'&&!this.children.length){this.value=items[0].value;}this.children.push(...items);},replaceChildren(...items){this.children=items;},setAttribute(k,v){this[k]=v;}});
	const root=node('main'),events={},pageEvents={},calls=[],token='0123456789abcdef0123456789abcdef';
	const document={hidden:false,createElement:node,getElementById:()=>root,querySelector:()=>({content:token}),addEventListener:(k,f)=>events[k]=f};root.ownerDocument=document;
	function image(){
		const b=new Uint8Array(1952),v=new DataView(b.buffer);b.set([75,67,72,73,1]);v.setUint32(8,896,true);v.setUint32(12,16,true);
		for(const [offset,size,magic] of [[16,896,'KCKM'],[912,16,'KCTD']]){
			b.set(Array.from(magic,c=>c.charCodeAt(0)),offset);b[offset+4]=1;b[offset+5]=5;v.setUint16(offset+6,44,true);v.setUint32(offset+8,0x53533434,true);
			let crc=0xffffffff;for(const x of b.subarray(offset,offset+size-4)){crc^=x;for(let i=0;i<8;i++)crc=(crc>>>1)^((crc&1)?0xedb88320:0);}v.setUint32(offset+size-4,(~crc)>>>0,true);
		}return b;
	}
	let current=image(),pending=null,approved=false,lose=false,loseStatus=false,loseCancel=false,delayed=false,failPrepare=false,failRead=false,loseSavePrepare=false,saveReserved=false,resume,saveState=0,navigated=null;
	let streamMode='',pulled=0,cancelled=0;
	const id=new Uint8Array([1,0,0,0,0,0,0,0]);
	const context=vm.createContext({document,window:{addEventListener:(k,f)=>pageEvents[k]=f},location:{protocol:'http:',assign:path=>navigated=path},Uint8Array,DataView,AbortController,setTimeout,clearTimeout,fetch:async(path,o)=>{
		assert.equal(o.headers['X-KeyCore-CSRF'],token);assert.equal(o.redirect,'error');assert.equal(o.cache,'no-store');assert.equal(o.method,'POST');assert.equal(o.referrerPolicy,'same-origin');
		const op=path.split('/').pop();calls.push(op);let status=200,out=new Uint8Array(0);
		if(op==='configuration'){assert.equal(o.body.length,0);if(failRead||pending||saveReserved)throw Error('read failure');out=current.slice();if(delayed){await new Promise(r=>resume=r);}}
		else if(op==='configuration-prepare-edit'){assert.equal(o.body.length,3904);if(failPrepare||o.body.subarray(0,1952).some((b,i)=>b!==current[i])){status=409;}else{pending=o.body.slice(1952);out=id;}}
		else if(op==='configuration-commit'){assert.deepEqual(o.body,id);if(!approved){status=403;}else{current=pending;}approved=false;pending=null;if(lose){throw Error('lost response');}}
		else if(op==='configuration-cancel'){assert.deepEqual(o.body,id);pending=null;if(loseCancel){throw Error('lost RAM cancel response');}}
		else if(op==='history-save-prepare-edit'){assert.equal(o.body.length,1952);if(o.body.some((b,i)=>b!==current[i])){status=403;}else{saveState=1;out=id;if(loseSavePrepare){saveReserved=true;throw Error('lost save reservation');}}}
		else if(op==='history-commit'){assert.deepEqual(o.body,id);out=Uint8Array.of(approved?1:4);approved=false;saveState=out[0];if(lose){throw Error('lost save response');}}
		else if(op==='history-status'){assert.deepEqual(o.body,id);out=Uint8Array.of(saveState);if(loseStatus){throw Error('lost status response');}}
		else if(op==='history-cancel'){assert.deepEqual(o.body,id);saveState=8;if(loseCancel){throw Error('lost cancel response');}}
		else if(op==='ui-close'){assert.equal(o.body.length,0);}
		else{assert.fail(path);}
		const headers={'Content-Type':'application/octet-stream','Content-Length':String(out.length)};
		if(op==='configuration'&&streamMode){
			const chunks=streamMode==='split'?[out.slice(0,7),out.slice(7)]:streamMode==='short'?[out.slice(0,-1)]:[out,Uint8Array.of(1),Uint8Array.of(2)];
			const body=new ReadableStream({pull(c){++pulled;if(chunks.length){c.enqueue(chunks.shift());}else{c.close();}},cancel(){++cancelled;}},{highWaterMark:0});return new Response(body,{status,headers});
		}
		return new Response(out.length?out:null,{status,headers});
	}});
	vm.runInContext(script,context);
	const [,,read,row,values,edit,,,dance,danceEdit,,changes,prepare,commit,cancel,status,save,check,,,importFile,importButton,history]=root.children;
	const field=values.children[2].children[0];
	assert.equal(prepare.disabled,true);assert.equal(commit.disabled,true);assert.equal(calls.length,0);
	async function load(){await read.onclick();assert.match(status.textContent,/現用RAM設定を取得/);}
	function change(v){field.value=String(v);edit.onclick();}
	async function reserve(){await prepare.onclick();assert.match(status.textContent,/予約済み/);assert.equal(field.disabled,true);}
	streamMode='oversized';await read.onclick();assert.match(status.textContent,/取得失敗/);assert.equal(pulled,2);assert.equal(cancelled,1);assert.equal(prepare.disabled,true);
	streamMode='short';await read.onclick();assert.match(status.textContent,/取得失敗/);assert.equal(prepare.disabled,true);
	streamMode='split';await load();streamMode='';change(1);assert.match(status.textContent,/不正/);assert.equal(prepare.disabled,true);
	const discard=root.children[1].children[3];assert.equal(discard.disabled,true);assert.equal(discard.hidden,true);const beforeDiscard=calls.length;change(4);assert.equal(read.disabled,true);assert.equal(discard.disabled,false);assert.equal(discard.hidden,false);await read.onclick();assert.equal(calls.length,beforeDiscard);assert.equal(field.value,'4');discard.onclick();assert.match(status.textContent,/編集候補を破棄/);assert.equal(calls.length,beforeDiscard);assert.equal(field.value,'0');assert.equal(changes.children.length,0);assert.equal(prepare.disabled,true);assert.equal(read.disabled,false);assert.equal(discard.hidden,true);
	change(4);assert.equal(history.disabled,true);assert.equal(changes.children.length,1);assert.equal(changes.children[0].textContent,'Layer 0 / 左手 Key 0: 無効 → A');assert.equal(changes.children[0].title,'0,0,0,0 → 4,0,0,0');await reserve();assert.equal(history.disabled,true);assert.equal(discard.disabled,true);discard.onclick();assert.deepEqual(pending.slice(912),current.slice(912));assert.equal(pending[28],4);
	await commit.onclick();assert.match(status.textContent,/適用結果未確認/);assert.equal(current[28],0);assert.equal(commit.disabled,true);assert.equal(field.value,'4');assert.equal(prepare.disabled,true);assert.equal(save.disabled,true);assert.equal(read.disabled,false);
	await load();assert.equal(field.value,'4');assert.equal(prepare.disabled,false);await reserve();approved=true;await commit.onclick();assert.match(status.textContent,/RAM適用・読戻し一致/);assert.equal(current[28],4);assert.equal(changes.children.length,0);
	change(5);await reserve();await cancel.onclick();assert.match(status.textContent,/取消しました/);assert.equal(pending,null);assert.equal(current[28],4);
	await reserve();loseCancel=true;await cancel.onclick();assert.match(status.textContent,/取消結果未確認/);assert.equal(field.value,'5');assert.equal(prepare.disabled,true);assert.equal(commit.disabled,true);const canceledCalls=calls.length;await cancel.onclick();await prepare.onclick();assert.equal(calls.length,canceledCalls);loseCancel=false;await load();assert.equal(prepare.disabled,false);
	failPrepare=true;await prepare.onclick();assert.match(status.textContent,/予約失敗/);assert.equal(commit.disabled,true);assert.equal(prepare.disabled,true);assert.equal(read.disabled,false);assert.equal(discard.disabled,false);assert.equal(field.value,'5');const failureCalls=calls.length;await prepare.onclick();assert.equal(calls.length,failureCalls);failRead=true;await read.onclick();assert.match(status.textContent,/再読込み失敗/);assert.equal(field.value,'5');assert.equal(prepare.disabled,true);failRead=false;failPrepare=false;await read.onclick();assert.match(status.textContent,/候補を保持/);assert.equal(prepare.disabled,false);assert.equal(field.value,'5');current=image();await prepare.onclick();assert.match(status.textContent,/予約失敗/);await read.onclick();assert.match(status.textContent,/現用RAM設定が変更/);assert.equal(field.value,'5');assert.equal(prepare.disabled,true);discard.onclick();assert.equal(save.disabled,true);assert.equal(prepare.disabled,true);
	await load();change(6);await reserve();approved=true;lose=true;await commit.onclick();assert.match(status.textContent,/適用結果未確認/);assert.equal(current[28],6);assert.equal(calls.filter(x=>x==='configuration-commit').length,3);
	assert.equal(field.value,'6');assert.equal(save.disabled,true);assert.equal(prepare.disabled,true);await load();assert.match(status.textContent,/適用候補と読戻しが一致/);assert.equal(field.value,'6');assert.equal(save.disabled,false);assert.equal(changes.children.length,0);
	lose=false;
	const binding={key:1,layer:0,term:180,taps:[[4,0,0,0],[5,0,0,0]],hold:[6,0,0,0],multiHolds:[[7,0,0,0],null]};
	dance.value=JSON.stringify([binding,binding]);danceEdit.onclick();assert.match(status.textContent,/不正/);assert.equal(prepare.disabled,true);
	dance.value=JSON.stringify([binding]);danceEdit.onclick();assert.equal(changes.children.length,1);await reserve();assert.equal(new DataView(pending.buffer).getUint32(12,true),48);approved=true;await commit.onclick();assert.match(status.textContent,/RAM適用・読戻し一致/);assert.deepEqual(JSON.parse(dance.value),[binding]);assert.equal(current[28],6);
	const [,,bindingLabel,termLabel,termEdit]=root.children[7].children, bindingSelect=bindingLabel.children[0],danceTerm=termLabel.children[0];
	assert.equal(bindingSelect.value,'0:1');assert.equal(danceTerm.value,'180');
	const binding2={...binding,key:2,layer:1,term:400};dance.value=JSON.stringify([binding,binding2]);danceEdit.onclick();await reserve();approved=true;await commit.onclick();
	bindingSelect.value='1:2';bindingSelect.onchange();assert.equal(danceTerm.value,'400');danceTerm.value='600';termEdit.onclick();assert.deepEqual(JSON.parse(dance.value),[binding,{...binding2,term:600}]);await reserve();approved=true;await commit.onclick();assert.equal(bindingSelect.value,'1:2');assert.equal(danceTerm.value,'600');
	dance.value='[]';danceEdit.onclick();assert.equal(termEdit.disabled,true);assert.equal(danceTerm.value,'');await reserve();approved=true;await commit.onclick();assert.equal(new DataView(current.buffer).getUint32(12,true),16);assert.deepEqual(JSON.parse(dance.value),[]);
	const full=root.children[7].children[6],fullKey=full.children[2].children[0],fullApply=full.children[13],fullRemove=full.children[14];fullKey.value='3';fullKey.onchange();full.children[7].children[1].children[0].value='8';fullApply.onclick();assert.deepEqual(JSON.parse(dance.value),[{key:3,layer:0,term:0,taps:[[8,0,0,0]],hold:[0,0,0,0],multiHolds:[null,null]}]);await reserve();approved=true;await commit.onclick();fullRemove.onclick();await reserve();approved=true;await commit.onclick();assert.deepEqual(JSON.parse(dance.value),[]);
	await save.onclick();assert.match(status.textContent,/保存予約済み/);await cancel.onclick();assert.equal(saveState,8);
	await save.onclick();await commit.onclick();assert.match(status.textContent,/保存未完了/);assert.equal(save.disabled,true);
	await load();await save.onclick();approved=true;await commit.onclick();assert.match(status.textContent,/保存処理中/);assert.equal(commit.disabled,true);assert.equal(check.disabled,false);await commit.onclick();
	await check.onclick();assert.match(status.textContent,/保存処理中/);saveState=2;await check.onclick();assert.match(status.textContent,/Flash保存完了/);
	await save.onclick();approved=true;lose=true;await commit.onclick();assert.match(status.textContent,/保存結果不明/);assert.equal(commit.disabled,true);assert.equal(save.disabled,true);assert.equal(calls.filter(x=>x==='history-commit').length,3);lose=false;
	assert.equal(cancel.disabled,true);assert.equal(read.disabled,true);assert.equal(check.disabled,false);assert.equal(history.disabled,true);
	loseStatus=true;await check.onclick();assert.match(status.textContent,/保存結果不明/);assert.equal(check.disabled,false);assert.equal(commit.disabled,true);loseStatus=false;
	for(const malformed of [0,255]){saveState=malformed;await check.onclick();assert.match(status.textContent,/保存結果不明/);assert.equal(check.disabled,false);assert.equal(save.disabled,true);assert.equal(commit.disabled,true);assert.equal(cancel.disabled,true);}
	saveState=2;await check.onclick();assert.match(status.textContent,/Flash保存完了/);assert.equal(calls.filter(x=>x==='history-commit').length,3);
	await save.onclick();loseCancel=true;await cancel.onclick();assert.match(status.textContent,/保存結果不明/);assert.equal(cancel.disabled,true);assert.equal(commit.disabled,true);assert.equal(check.disabled,false);loseCancel=false;
	await check.onclick();assert.match(status.textContent,/保存未完了/);assert.equal(save.disabled,true);
	await load();loseSavePrepare=true;await save.onclick();assert.match(status.textContent,/保存予約失敗/);assert.equal(field.value,String(current[28]));assert.equal(save.disabled,true);assert.equal(commit.disabled,true);const saveCalls=calls.length;await save.onclick();assert.equal(calls.length,saveCalls);await read.onclick();assert.match(status.textContent,/再読込み失敗/);assert.equal(save.disabled,true);saveReserved=false;loseSavePrepare=false;await load();assert.equal(save.disabled,false);
	current=image();await save.onclick();assert.match(status.textContent,/保存予約失敗/);assert.equal(commit.disabled,true);await load();assert.equal(field.value,'0');assert.equal(save.disabled,false);
	// 変換済みKCHIの読込みは通信を行わず、不正ファイルで既存候補を変更しない。
	const imported=image(); imported[28]=7; let crc=0xffffffff;for(const x of imported.subarray(16,908)){crc^=x;for(let i=0;i<8;i++)crc=(crc>>>1)^((crc&1)?0xedb88320:0);}new DataView(imported.buffer).setUint32(908,(~crc)>>>0,true);
	const previousCalls=calls.length;importFile.files=[new Blob([imported.slice(0,700),imported.slice(700)])];await importButton.onclick();
	assert.match(status.textContent,/KCHI読込み済み/);assert.equal(field.value,'7');assert.equal(calls.length,previousCalls);
	const broken=imported.slice();broken[28]=8;importFile.files=[new Blob([broken])];await importButton.onclick();assert.match(status.textContent,/不正/);assert.equal(field.value,'7');assert.equal(calls.length,previousCalls);
	let importedPulls=0,importedCancels=0;const overlength=[imported,Uint8Array.of(1),Uint8Array.of(2)];
	importFile.files=[{size:imported.length,stream:()=>new ReadableStream({pull(c){importedPulls++;if(overlength.length)c.enqueue(overlength.shift());else c.close();},cancel(){importedCancels++;}},{highWaterMark:0})}];
	await importButton.onclick();assert.match(status.textContent,/不正/);assert.equal(importedPulls,2);assert.equal(importedCancels,1);assert.equal(field.value,'7');assert.equal(calls.length,previousCalls);
	importFile.files=[{size:imported.length,stream:()=>new Blob([imported.slice(0,-1)]).stream()}];await importButton.onclick();assert.match(status.textContent,/不正/);assert.equal(field.value,'7');
	await reserve();assert.deepEqual(pending,imported);approved=true;await commit.onclick();assert.match(status.textContent,/RAM適用・読戻し一致/);assert.deepEqual(current,imported);
	delayed=true;const reading=read.onclick();const n=calls.length;await read.onclick();assert.equal(calls.length,n);assert.equal(history.disabled,true);await history.onclick();assert.equal(calls.length,n);pageEvents.pagehide();resume();await reading;
	assert.equal(root.children.length,0);assert.equal(commit.disabled,true);await read.onclick();assert.equal(calls.length,n);
	delayed=false;const importEditor=vm.runInContext("mountConfigurationEditor(document.getElementById('editor'),document.querySelector('meta[name=keycore-csrf]').content)",context);
	const importControls=root.children;await importControls[2].onclick();let fileCancelled=0;importControls[20].files=[{size:imported.length,stream:()=>new ReadableStream({cancel(){fileCancelled++;}})}];
	const beforeCloseCalls=calls.length,importTask=importControls[21].onclick();importEditor.clear();await importTask;assert.equal(fileCancelled,1);assert.equal(calls.length,beforeCloseCalls);assert.equal(root.children.length,0);
	vm.runInContext("mountConfigurationEditor(document.getElementById('editor'),document.querySelector('meta[name=keycore-csrf]').content)",context);
	const nav=root.children[root.children.length-1];assert.equal(nav.disabled,false);await nav.onclick();assert.equal(navigated,'/history');assert.equal(calls[calls.length-1],'ui-close');assert.equal(root.children.length,0);
	console.log('Manager configuration page PASS');
}
main().catch(e=>{console.error(e);process.exitCode=1;});
