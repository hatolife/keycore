const assert=require('node:assert/strict');
const qr=require('../configurator/oath-qr.js');
const uri='otpauth://totp/Test:example?secret=GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ&issuer=Test';
const blob={type:'image/png',size:128};
async function main(){
	let closed=0,decoded=0,live=true;
	const bitmap={width:320,height:240,close(){ ++closed; }};
	const good={format:'qr_code',rawValue:uri};
	const opts={createBitmap:async()=>bitmap,createDetector:async()=>({detect:async()=>{ ++decoded; return [good]; }}),alive:()=>live};
	const record=await qr.readImage(blob,opts); assert.equal(record.issuer,'Test'); assert.equal(record.account,'example'); assert.equal(record.secret.length,20); record.secret.fill(0);
	assert.equal(closed,1); assert.equal(decoded,1);
	for(const input of [null,{type:'image/svg+xml',size:100},{type:'image/png',size:0},{type:'image/png',size:8388609}]){ await assert.rejects(qr.readImage(input,opts)); }
	assert.equal(decoded,1);
	for(const results of [[],[good,good],[{format:'ean_13',rawValue:uri}],[{format:'qr_code',rawValue:'https://example.com'}]]){
		await assert.rejects(qr.readImage(blob,{...opts,createDetector:async()=>({detect:async()=>results})}));
	}
	await assert.rejects(qr.readImage(blob,{...opts,createBitmap:async()=>({...bitmap,width:5000})}));
	await assert.rejects(qr.readImage(blob,{...opts,createDetector:async()=>({detect:async()=>{ live=false; return [good]; }})}));
	assert.equal(closed,7); live=true;
	await assert.rejects(qr.readImage(blob,{...opts,createDetector:async()=>null}));
	const item={kind:'file',type:'image/png',getAsFile:()=>blob};
	assert.equal(qr.clipboardImage({items:[{kind:'string',type:'text/plain'},item]}),blob);
	assert.throws(()=>qr.clipboardImage({items:[item,item]})); assert.throws(()=>qr.clipboardImage({items:[]}));
	assert.throws(()=>qr.clipboardImage({items:[{...item,type:'image/svg+xml'}]}));
	console.log('OATH QR import PASS');
}
main().catch(error=>{ console.error(error.message); process.exitCode=1; });
