'use strict';
const assert=require('node:assert/strict'),fs=require('node:fs'),vm=require('node:vm'),crypto=require('node:crypto');
async function main(){
	const h=fs.readFileSync('keycore/include/keycore/manager_owner_ui_generated.hpp','utf8'),script=h.match(/<script>([\s\S]*?)<\/script>/)[1];
	assert.ok(h.includes('hash[]="'+crypto.createHash('sha256').update(script).digest('base64')+'"'));
	const root={children:[],append(...items){this.children.push(...items);}},node=()=>({value:'',textContent:'',disabled:false,setAttribute(){}}),handlers={};
	root.ownerDocument={createElement:node};const calls=[],bodies=[];let approved=false,occupied=false,lost=false,recoveryReady=false,lostOp='',cancelled=false;
	const id=Uint8Array.of(1,0,0,0,0,0,0,0),next=Uint8Array.of(2,0,0,0,0,0,0,0),key=Uint8Array.from({length:32},(_,i)=>i+1);
	const context={root,window:{isSecureContext:true,addEventListener(k,f){handlers[k]=f;}},location:{protocol:'https:'},document:{getElementById:()=>root,querySelector:()=>({content:'0123456789abcdef0123456789abcdef'}),addEventListener(k,f){handlers[k]=f;}},Uint8Array,TextEncoder,AbortController,setTimeout,clearTimeout,fetch:async(path,o)=>{
		const op=path.split('/').pop(),b=o.body;calls.push(op);bodies.push(b);assert.equal(o.headers['X-KeyCore-CSRF'],'0123456789abcdef0123456789abcdef');assert.equal(o.cache,'no-store');let reply=new Uint8Array(0),status=200;
		if(op==='owner-enrollment-prepare'){reply=id;}
		else if(op==='owner-enrollment-begin'){assert(approved);approved=false;assert.deepEqual(b.slice(0,8),id);assert.equal(Buffer.from(b.slice(8)).toString(),'test passphrase');reply=key;}
		else if(op==='owner-enrollment-confirm'){assert.deepEqual(b.slice(0,8),id);assert.deepEqual(b.slice(8),key);reply=next;}
		else if(op==='owner-enrollment-commit'){assert(approved);approved=false;assert.deepEqual(b,next);occupied=true;reply=Uint8Array.of(1);}
		else if(op==='owner-enrollment-status'){assert(occupied);reply=Uint8Array.of(2);}
		else if(op==='owner-recovery-prepare'){assert(occupied);reply=id;}
		else if(op==='owner-recovery-begin'){assert(approved);approved=false;assert.deepEqual(b.slice(0,8),id);assert.deepEqual(b.slice(8,40),key);assert.equal(Buffer.from(b.slice(40)).toString(),'next passphrase');reply=Uint8Array.of(1);}
		else if(op==='owner-recovery-status'){reply=Uint8Array.of(cancelled?3:recoveryReady?5:2);}
		else if(op==='owner-recovery-cancel'){assert.deepEqual(b,id);cancelled=true;reply=Uint8Array.of(3);}
		else if(op==='owner-recovery-token'){assert(recoveryReady);assert.deepEqual(b,id);reply=key.map(x=>x+32);}
		else if(op==='owner-recovery-confirm'){assert.deepEqual(b.slice(8),key.map(x=>x+32));reply=next;}
		else if(op==='owner-recovery-commit'){assert(approved);approved=false;assert.deepEqual(b,next);recoveryReady=false;reply=Uint8Array.of(1);}
		else if(op==='owner-login-begin'){assert(occupied);reply=id.slice(0,4);}
		else if(op==='owner-authenticate'){assert.equal(Buffer.from(b.slice(4)).toString(),'test passphrase');}
		else if(op==='vault-unlock'){assert.equal(Buffer.from(b).toString(),'test passphrase');if(lost)throw Error('lost');}
		else if(op!=='vault-lock'&&op!=='owner-logout')assert.fail(op);
		if(op===lostOp)throw Error('lost response');
		return new Response(reply,{status,headers:{'Content-Type':'application/octet-stream','Content-Length':String(reply.length)}});
	}};
	vm.runInNewContext(script,context);const [, ,password,,recovery,token,...rest]=root.children,buttons=rest.slice(0,13),status=rest[13];
	assert(buttons[1].disabled);await buttons[0].onclick();assert(!buttons[1].disabled);approved=true;password.value='test passphrase';await buttons[1].onclick();assert.equal(password.value,'');assert.equal(token.textContent,Buffer.from(key).toString('hex'));
	recovery.value=token.textContent;await buttons[2].onclick();assert.equal(recovery.value,'');assert.equal(token.textContent,'');approved=true;lostOp='owner-enrollment-commit';await buttons[3].onclick();assert.match(status.textContent,/保存結果未確認/);assert(!buttons[4].disabled);assert(buttons.filter((_,i)=>i!==4).every(b=>b.disabled));assert(password.disabled&&recovery.disabled);const beforeStatus=calls.length;await buttons[3].onclick();await buttons[5].onclick();assert.equal(calls.length,beforeStatus);lostOp='owner-enrollment-status';await buttons[4].onclick();assert.match(status.textContent,/保存結果未確認/);assert(!buttons[4].disabled);lostOp='';await buttons[4].onclick();assert.match(status.textContent,/登録完了/);assert.equal(calls.filter(x=>x==='owner-enrollment-commit').length,1);assert(buttons[7].disabled);
	password.value='test passphrase';await buttons[6].onclick();assert(!buttons[7].disabled);password.value='test passphrase';await buttons[7].onclick();await buttons[8].onclick();assert.match(status.textContent,/ロック/);
	lost=true;password.value='test passphrase';await buttons[7].onclick();assert.match(status.textContent,/自動再送しません/);assert(buttons[7].disabled);assert.equal(password.value,'');await buttons[9].onclick();assert.match(status.textContent,/ログアウト/);
	await buttons[10].onclick();assert(!buttons[11].disabled&&buttons[12].disabled);password.value='next passphrase';recovery.value=Buffer.from(key).toString('hex');approved=true;lostOp='owner-recovery-begin';await buttons[11].onclick();assert.match(status.textContent,/保存結果未確認/);assert.equal(password.value,'');assert.equal(recovery.value,'');assert(buttons[12].disabled&&buttons[11].disabled&&buttons[5].disabled&&!buttons[4].disabled);lostOp='';recoveryReady=true;await buttons[4].onclick();assert.equal(calls.filter(x=>x==='owner-recovery-begin').length,1);assert(!buttons[12].disabled);await buttons[12].onclick();assert.equal(token.textContent,Buffer.from(key.map(x=>x+32)).toString('hex'));recovery.value=token.textContent;await buttons[2].onclick();assert.equal(token.textContent,'');approved=true;await buttons[3].onclick();await buttons[4].onclick();assert.match(status.textContent,/復旧完了/);assert(buttons[7].disabled);
	await buttons[10].onclick();lostOp='owner-recovery-cancel';await buttons[5].onclick();assert.match(status.textContent,/保存結果未確認/);assert(buttons[5].disabled&&!buttons[4].disabled);lostOp='';await buttons[4].onclick();assert.match(status.textContent,/復旧中断/);assert.equal(calls.filter(x=>x==='owner-recovery-cancel').length,1);
	assert(bodies.every(b=>b.every(x=>x===0)));password.value='test passphrase';handlers.pagehide();assert.equal(password.value,'');assert(buttons.every(b=>b.disabled));
	const count=calls.length;root.children=[];context.location.protocol='http:';vm.runInNewContext(script,{...context});const insecure=root.children.slice(6,19);assert(insecure.every(b=>b.disabled)&&root.children[2].disabled&&root.children[4].disabled);await insecure[0].onclick();assert.equal(calls.length,count);
	// ログイン開始応答が保留中でも画面失効時に未送信パスフレーズを消去する。
	root.children=[];context.location.protocol='https:';let captured,resume,signal;const delayedCalls=[];
	class TrackingEncoder extends TextEncoder{encode(text){captured=super.encode(text);return captured;}}
	vm.runInNewContext(script,{...context,TextEncoder:TrackingEncoder,fetch:async(path,o)=>{
		delayedCalls.push(path);signal=o.signal;await new Promise(resolve=>{resume=resolve;});return new Response(Uint8Array.of(1,0,0,0),{headers:{'Content-Type':'application/octet-stream','Content-Length':'4'}});
	}});
	const login=root.children[12];root.children[2].value='test passphrase';const pending=login.onclick();assert(captured.some(x=>x));assert.equal(typeof resume,'function');handlers.pagehide();assert(signal.aborted);assert(captured.every(x=>!x));resume();await pending;assert.deepEqual(delayedCalls,['/api/v1/owner-login-begin']);assert(root.children.slice(6,19).every(b=>b.disabled));
	console.log('secure owner browser page PASS');
}
main().catch(e=>{console.error(e);process.exitCode=1;});
