// QR画像を外部通信なしで読み取る。未対応ブラウザではURI・Base32の手動入力を利用する。
const KeyCoreOathQr=(()=>{
	const importer=typeof module!=='undefined'&&module.exports?require('./oath-import.js'):KeyCoreOathImport;
	const MaxBytes=8*1024*1024,MaxPixels=12*1024*1024,MaxSide=4096;
	const types=['image/png','image/jpeg','image/webp'];
	const invalid=()=>new Error('未対応または不正なOATH QR画像です。');
	const unsupported=()=>new Error('このブラウザはQR画像の認識に対応していません。URIまたはBase32を入力してください。');
	// 認識器はローカル実装のみ。将来の同梱デコーダーも同じ契約で追加する。
	async function nativeDetector(){
		if(typeof globalThis.BarcodeDetector!=='function'){ throw unsupported(); }
		const Detector=globalThis.BarcodeDetector;
		if(typeof Detector.getSupportedFormats==='function' && !(await Detector.getSupportedFormats()).includes('qr_code')){ throw unsupported(); }
		return new Detector({formats:['qr_code']});
	}
	// 画像の取込みと認識を分離し、キャンセル時には返却済みシードも消去する。
	async function readImage(blob,{createBitmap=globalThis.createImageBitmap,createDetector=nativeDetector,alive=()=>true}={}){
		if(!blob || !types.includes(blob.type) || !Number.isSafeInteger(blob.size) || blob.size<1 || blob.size>MaxBytes || !alive()){ throw invalid(); }
		if(typeof createBitmap!=='function'){ throw unsupported(); }
		const detector=await createDetector();
		if(!detector || typeof detector.detect!=='function'){ throw unsupported(); }
		let bitmap;
		try{
			if(!alive()){ throw invalid(); }
			bitmap=await createBitmap(blob);
			if(!bitmap || !Number.isSafeInteger(bitmap.width) || !Number.isSafeInteger(bitmap.height) || bitmap.width<1 || bitmap.height<1 || bitmap.width>MaxSide || bitmap.height>MaxSide || bitmap.width*bitmap.height>MaxPixels || !alive()){ throw invalid(); }
			const results=await detector.detect(bitmap);
			if(!alive() || !Array.isArray(results) || results.length!==1 || results[0]?.format!=='qr_code' || typeof results[0].rawValue!=='string'){ throw invalid(); }
			const record=importer.parseUri(results[0].rawValue);
			if(!alive()){ record.secret.fill(0); throw invalid(); }
			return record;
		}catch{ throw invalid(); }
		finally{ if(bitmap && typeof bitmap.close==='function'){ bitmap.close(); } }
	}
	// pasteイベントの画像だけを受け取る。複数画像や文字列との自動連結は行わない。
	function clipboardImage(data){
		const images=Array.from(data?.items||[]).filter(item=>item.kind==='file' && String(item.type).startsWith('image/'));
		if(images.length!==1 || !types.includes(images[0].type)){ throw invalid(); }
		const blob=images[0].getAsFile();
		if(!blob || !types.includes(blob.type) || !Number.isSafeInteger(blob.size) || blob.size<1 || blob.size>MaxBytes){ throw invalid(); }
		return blob;
	}
	return Object.freeze({readImage,clipboardImage});
})();
if(typeof module!=='undefined'&&module.exports){ module.exports=KeyCoreOathQr; }
