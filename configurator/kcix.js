// 入力拡張の設定候補をKCIX v1〜v5へ変換する。通信・権限確認・保存は行わない。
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
		if(!c||(c.tapOnPress!==undefined&&typeof c.tapOnPress!=='boolean')||(c.tappingTerm!==undefined&&!uint(c.tappingTerm,10000))||(c.debounceMs!==undefined&&!uint(c.debounceMs,100))||!Array.isArray(c.combos)||c.combos.length>16||!Array.isArray(c.steps)||c.steps.length>64||!Array.isArray(c.triggers)||c.triggers.length>8||!Array.isArray(c.overrides)||c.overrides.length>32||!uint(c.comboTerm,100)||!c.comboTerm){ fail(); }
		let used=g.reserved;
		for(let i=0;i<c.combos.length;i++){
			const r=c.combos[i]; if(!r||!bits(r.keys,keyMask)||(r.keys&g.reserved)||!layer(r.layers)||!usage(r.usage)||!byte(r.mods)){ fail(); }
			let count=0; for(let k=r.keys;k;k&=k-1n){ count++; } if(count<2||count>4){ fail(); }
			for(let j=0;j<i;j++){ const o=c.combos[j]; if((r.layers&o.layers)&&(r.keys&o.keys)){ fail(); } }
			used|=r.keys;
		}
		let macros=[];
		if(c.macros!==undefined){
			if(!Array.isArray(c.macros)||!c.macros.length||c.macros.length>8||c.macroKey!==64){ fail(); } macros=c.macros;
		}else if(c.steps.length){ macros=[{key:c.macroKey,count:c.steps.length}]; }
		else if(c.macroKey!==64){ fail(); }
		let offset=0;
		for(const m of macros){
			if(!m||!uint(m.key,g.keys-1)||(used&(1n<<BigInt(m.key)))||!uint(m.count,c.steps.length-offset)||!m.count){ fail(); }
			used|=1n<<BigInt(m.key);
			const held=new Set(); let wait=0;
			for(const s of c.steps.slice(offset,offset+m.count)){
			if(!s||!uint(s.op,2)||!byte(s.usage)||!byte(s.mods)||!uint(s.ms,5000)){ fail(); }
			if(s.op===2){ if(s.usage||s.mods||!s.ms||(wait+=s.ms)>20000){ fail(); } continue; }
			if(s.ms||(s.usage&&!usage(s.usage))||(!s.usage&&!s.mods)){ fail(); }
			const id=s.usage*256+s.mods;
			if(s.op===0){ if(held.has(id)||held.size===8){ fail(); } held.add(id); }
			else if(!held.delete(id)){ fail(); }
		}
			if(held.size){ fail(); } offset+=m.count;
		}
		if(offset!==c.steps.length){ fail(); }
		for(const t of c.triggers){
			if(!t||!uint(t.key,g.keys-1)||!byte(t.mods)||!uint(t.layer,g.layers-1)||(!t.mods&&!t.layer)||!uint(t.timeout,60000)||!t.timeout||(used&(1n<<BigInt(t.key)))){ fail(); } used|=1n<<BigInt(t.key);
		}
		for(const r of c.overrides){
			if(!r||!usage(r.trigger)||!usage(r.replacement)||!byte(r.required)||!r.required||!byte(r.forbidden)||!byte(r.suppress)||!byte(r.replacementMods)||(r.required&r.forbidden)||(r.suppress&~r.required)||!layer(r.layers)){ fail(); }
		}
	}
	function length(nc,ns,nt,nr){ return 24+16*nc+6*ns+8*nt+12*nr; }
	// 繰り返しを保存前に展開し、実行時のループや無制限の命令生成を避ける。
	function expand(c){
		if(!c||!Array.isArray(c.macros)||!c.macros.some(m=>m&&m.repeat!==undefined)){ return c; }
		if(c.macros.length>8||!Array.isArray(c.steps)||c.steps.length>64){ fail(); }
		const macros=[],steps=[]; let offset=0;
		for(const m of c.macros){
			if(!m||!uint(m.count,c.steps.length-offset)||!m.count){ fail(); }
			const repeat=m.repeat===undefined?1:m.repeat;
			if(!uint(repeat,64)||!repeat||steps.length+m.count*repeat>64){ fail(); }
			const part=c.steps.slice(offset,offset+m.count); offset+=m.count;
			for(let i=0;i<repeat;i++){ steps.push(...part); }
			macros.push({key:m.key,count:m.count*repeat});
		}
		if(offset!==c.steps.length){ fail(); } return {...c,macros,steps};
	}
	function encode(c,g){
		validate(c,g); c=expand(c); validate(c,g); const nc=c.combos.length,ns=c.steps.length,nt=c.triggers.length,nr=c.overrides.length;
		const bytes=new Uint8Array(length(nc,ns,nt,nr)),v=new DataView(bytes.buffer);
		bytes.set([75,67,73,88,c.tapOnPress?5:c.debounceMs?4:c.tappingTerm?3:c.macros?2:1,g.keys,g.layers,(c.debounceMs??0)|(c.tapOnPress?128:0)]); v.setUint32(8,g.board,true); bytes.set([nc,ns,nt,nr,c.comboTerm,c.macroKey],12); v.setUint16(18,c.tappingTerm??0,true);
		let p=20;
		for(const r of c.combos){ v.setBigUint64(p,r.keys,true); v.setUint32(p+8,r.layers,true); bytes.set([r.usage,r.mods],p+12); p+=16; }
		let next=0,slot=0;
		for(let i=0;i<c.steps.length;i++){ const s=c.steps[i]; bytes.set([s.op,s.usage,s.mods],p); if(c.macros&&slot<c.macros.length&&i===next){ bytes[p+3]=c.macros[slot].key+1; next+=c.macros[slot++].count; } v.setUint16(p+4,s.ms,true); p+=6; }
		for(const t of c.triggers){ bytes.set([t.key,t.mods,t.layer],p); v.setUint32(p+4,t.timeout,true); p+=8; }
		for(const r of c.overrides){ bytes.set([r.trigger,r.required,r.forbidden,r.suppress,r.replacement,r.replacementMods],p); v.setUint32(p+8,r.layers,true); p+=12; }
		v.setUint32(p,crc32(bytes.subarray(0,p)),true); return bytes;
	}
	function decode(bytes,g){
		geometry(g);
		if(!(bytes instanceof Uint8Array)||bytes.length<24||bytes.length>1112||String.fromCharCode(...bytes.subarray(0,4))!=='KCIX'||(bytes[4]<1||bytes[4]>5)||bytes[5]!==g.keys||bytes[6]!==g.layers){ fail(); }
		const v=new DataView(bytes.buffer,bytes.byteOffset,bytes.byteLength),nc=bytes[12],ns=bytes[13],nt=bytes[14],nr=bytes[15];
		const term=v.getUint16(18,true),debounce=bytes[7]&127,tap=!!(bytes[7]&128); if((bytes[4]<3&&term)||(bytes[4]===3&&!term)||term>10000||(bytes[4]<4&&debounce)||(bytes[4]===4&&!debounce)||debounce>100||tap!==(bytes[4]===5)){ fail(); }
		if(v.getUint32(8,true)!==g.board||nc>16||ns>64||nt>8||nr>32||bytes.length!==length(nc,ns,nt,nr)||v.getUint32(bytes.length-4,true)!==crc32(bytes.subarray(0,-4))){ fail(); }
		const c={combos:[],steps:[],triggers:[],overrides:[],comboTerm:bytes[16],macroKey:bytes[17]}; if(term)c.tappingTerm=term; if(debounce)c.debounceMs=debounce; if(tap)c.tapOnPress=true; let p=20;
		for(let i=0;i<nc;i++,p+=16){ if(bytes[p+14]||bytes[p+15]){ fail(); } c.combos.push({keys:v.getBigUint64(p,true),layers:v.getUint32(p+8,true),usage:bytes[p+12],mods:bytes[p+13]}); }
		if(bytes[4]===2){ if(!ns||c.macroKey!==64){ fail(); } c.macros=[]; }
		else if(bytes[4]>=3&&ns&&c.macroKey===64){ c.macros=[]; }
		for(let i=0;i<ns;i++,p+=6){
			const marker=bytes[p+3];
			if(c.macros){ if(marker){ if(c.macros.length===8||marker>g.keys){ fail(); } c.macros.push({key:marker-1,count:0}); } if(!c.macros.length){ fail(); } c.macros[c.macros.length-1].count++; }
			else if(marker){ fail(); }
			c.steps.push({op:bytes[p],usage:bytes[p+1],mods:bytes[p+2],ms:v.getUint16(p+4,true)});
		}
		for(let i=0;i<nt;i++,p+=8){ if(bytes[p+3]){ fail(); } c.triggers.push({key:bytes[p],mods:bytes[p+1],layer:bytes[p+2],timeout:v.getUint32(p+4,true)}); }
		for(let i=0;i<nr;i++,p+=12){ if(bytes[p+6]||bytes[p+7]){ fail(); } c.overrides.push({trigger:bytes[p],required:bytes[p+1],forbidden:bytes[p+2],suppress:bytes[p+3],replacement:bytes[p+4],replacementMods:bytes[p+5],layers:v.getUint32(p+8,true)}); }
		validate(c,g); return c;
	}
	return Object.freeze({encode,decode});
})();
if(typeof module!=='undefined'&&module.exports){ module.exports=KeyCoreInputExtensions; }
