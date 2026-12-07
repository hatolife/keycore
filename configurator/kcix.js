// 入力拡張の設定候補をKCIX v1へ変換する。通信・権限確認・保存は行わない。
const KeyCoreInputExtensions=(()=>{
	const fail=()=>{ throw new Error('入力拡張の設定形式または割当が不正です。'); };
	const uint=(n,max)=>Number.isInteger(n)&&n>=0&&n<=max, usage=n=>uint(n,223)&&n>=4;
	const bits=(n,max)=>typeof n==='bigint'&&n>=0n&&n<=max;
	function crc32(bytes){ let c=0xffffffff; for(const b of bytes){ c^=b; for(let i=0;i<8;i++){ c=(c>>>1)^((c&1)?0xedb88320:0); } } return (~c)>>>0; }
	function geometry(g){
		if(!g||!uint(g.board,0xffffffff)||!g.board||!uint(g.keys,64)||!g.keys||!uint(g.layers,32)||!g.layers||!bits(g.reserved,(1n<<64n)-1n)){ fail(); }
		return {keyMask:(1n<<BigInt(g.keys))-1n,layerMask:(1n<<BigInt(g.layers))-1n};
	}
	function validate(c,g){
		const {keyMask,layerMask}=geometry(g);
		const layer=n=>uint(n,0xffffffff)&&n!==0&&(BigInt(n)&~layerMask)===0n, byte=n=>uint(n,255);
		if(!c||!Array.isArray(c.combos)||c.combos.length>16||!Array.isArray(c.steps)||c.steps.length>64||!Array.isArray(c.triggers)||c.triggers.length>8||!Array.isArray(c.overrides)||c.overrides.length>32||!uint(c.comboTerm,100)||!c.comboTerm){ fail(); }
		let used=g.reserved;
		for(let i=0;i<c.combos.length;i++){
			const r=c.combos[i]; if(!r||!bits(r.keys,keyMask)||(r.keys&g.reserved)||!layer(r.layers)||!usage(r.usage)||!byte(r.mods)){ fail(); }
			let count=0; for(let k=r.keys;k;k&=k-1n){ count++; } if(count<2||count>4){ fail(); }
			for(let j=0;j<i;j++){ const o=c.combos[j]; if((r.layers&o.layers)&&(r.keys&o.keys)){ fail(); } }
			used|=r.keys;
		}
		if(c.steps.length){
			if(!uint(c.macroKey,g.keys-1)||(used&(1n<<BigInt(c.macroKey)))){ fail(); } used|=1n<<BigInt(c.macroKey);
		}else if(c.macroKey!==64){ fail(); }
		const held=new Set(); let wait=0;
		for(const s of c.steps){
			if(!s||!uint(s.op,2)||!byte(s.usage)||!byte(s.mods)||!uint(s.ms,5000)){ fail(); }
			if(s.op===2){ if(s.usage||s.mods||!s.ms||(wait+=s.ms)>20000){ fail(); } continue; }
			if(s.ms||(s.usage&&!usage(s.usage))||(!s.usage&&!s.mods)){ fail(); }
			const id=s.usage*256+s.mods;
			if(s.op===0){ if(held.has(id)||held.size===8){ fail(); } held.add(id); }
			else if(!held.delete(id)){ fail(); }
		}
		if(held.size){ fail(); }
		for(const t of c.triggers){
			if(!t||!uint(t.key,g.keys-1)||!byte(t.mods)||!uint(t.layer,g.layers-1)||(!t.mods&&!t.layer)||!uint(t.timeout,60000)||!t.timeout||(used&(1n<<BigInt(t.key)))){ fail(); } used|=1n<<BigInt(t.key);
		}
		for(const r of c.overrides){
			if(!r||!usage(r.trigger)||!usage(r.replacement)||!byte(r.required)||!r.required||!byte(r.forbidden)||!byte(r.suppress)||!byte(r.replacementMods)||(r.required&r.forbidden)||(r.suppress&~r.required)||!layer(r.layers)){ fail(); }
		}
	}
	function length(nc,ns,nt,nr){ return 24+16*nc+6*ns+8*nt+12*nr; }
	function encode(c,g){
		validate(c,g); const nc=c.combos.length,ns=c.steps.length,nt=c.triggers.length,nr=c.overrides.length;
		const bytes=new Uint8Array(length(nc,ns,nt,nr)),v=new DataView(bytes.buffer);
		bytes.set([75,67,73,88,1,g.keys,g.layers,0]); v.setUint32(8,g.board,true); bytes.set([nc,ns,nt,nr,c.comboTerm,c.macroKey],12);
		let p=20;
		for(const r of c.combos){ v.setBigUint64(p,r.keys,true); v.setUint32(p+8,r.layers,true); bytes.set([r.usage,r.mods],p+12); p+=16; }
		for(const s of c.steps){ bytes.set([s.op,s.usage,s.mods],p); v.setUint16(p+4,s.ms,true); p+=6; }
		for(const t of c.triggers){ bytes.set([t.key,t.mods,t.layer],p); v.setUint32(p+4,t.timeout,true); p+=8; }
		for(const r of c.overrides){ bytes.set([r.trigger,r.required,r.forbidden,r.suppress,r.replacement,r.replacementMods],p); v.setUint32(p+8,r.layers,true); p+=12; }
		v.setUint32(p,crc32(bytes.subarray(0,p)),true); return bytes;
	}
	function decode(bytes,g){
		geometry(g);
		if(!(bytes instanceof Uint8Array)||bytes.length<24||bytes.length>1112||String.fromCharCode(...bytes.subarray(0,4))!=='KCIX'||bytes[4]!==1||bytes[5]!==g.keys||bytes[6]!==g.layers||bytes[7]||bytes[18]||bytes[19]){ fail(); }
		const v=new DataView(bytes.buffer,bytes.byteOffset,bytes.byteLength),nc=bytes[12],ns=bytes[13],nt=bytes[14],nr=bytes[15];
		if(v.getUint32(8,true)!==g.board||nc>16||ns>64||nt>8||nr>32||bytes.length!==length(nc,ns,nt,nr)||v.getUint32(bytes.length-4,true)!==crc32(bytes.subarray(0,-4))){ fail(); }
		const c={combos:[],steps:[],triggers:[],overrides:[],comboTerm:bytes[16],macroKey:bytes[17]}; let p=20;
		for(let i=0;i<nc;i++,p+=16){ if(bytes[p+14]||bytes[p+15]){ fail(); } c.combos.push({keys:v.getBigUint64(p,true),layers:v.getUint32(p+8,true),usage:bytes[p+12],mods:bytes[p+13]}); }
		for(let i=0;i<ns;i++,p+=6){ if(bytes[p+3]){ fail(); } c.steps.push({op:bytes[p],usage:bytes[p+1],mods:bytes[p+2],ms:v.getUint16(p+4,true)}); }
		for(let i=0;i<nt;i++,p+=8){ if(bytes[p+3]){ fail(); } c.triggers.push({key:bytes[p],mods:bytes[p+1],layer:bytes[p+2],timeout:v.getUint32(p+4,true)}); }
		for(let i=0;i<nr;i++,p+=12){ if(bytes[p+6]||bytes[p+7]){ fail(); } c.overrides.push({trigger:bytes[p],required:bytes[p+1],forbidden:bytes[p+2],suppress:bytes[p+3],replacement:bytes[p+4],replacementMods:bytes[p+5],layers:v.getUint32(p+8,true)}); }
		validate(c,g); return c;
	}
	return Object.freeze({encode,decode});
})();
if(typeof module!=='undefined'&&module.exports){ module.exports=KeyCoreInputExtensions; }
