// 変更を明示したSecure評価ページのみに収録する。旧・新パスフレーズを保存しない。
function mountCredentialChange(el,buttons){
	const current=el('input'),replacement=el('input'),again=el('input'),fields=el('div');
	buttons.push(el('button','パスフレーズ変更の準備'),el('button','物理承認後に変更開始'));
	buttons[5].textContent='登録・復旧・変更取消';
	for(const [input,title] of [[current,'現在のパスフレーズ'],[replacement,'新しいパスフレーズ'],[again,'新しいパスフレーズ（確認）']]){
		input.type='password';input.maxLength=128;input.autocomplete='off';
		const label=el('label',title);label.append(input);fields.append(label);
	}
	function erase(){current.value=replacement.value=again.value='';}
	function sync(visible,enabled){
		fields.hidden=!visible;current.disabled=replacement.disabled=again.disabled=!visible||!enabled;
	}
	function collect(id,status){
		let old=null,next=null;
		try{
			if(replacement.value!==again.value||replacement.value===current.value){
				status.textContent='新しいパスフレーズは現在のものと異なる値を、確認欄と同じ内容で入力してください。';
				return null;
			}
			old=new TextEncoder().encode(current.value);next=new TextEncoder().encode(replacement.value);
			if([old,next].some(x=>x.length<8||x.length>128)){
				status.textContent='パスフレーズはUTF-8で8〜128バイトにしてください。';return null;
			}
			const body=new Uint8Array(9+old.length+next.length);
			body.set(id);body[8]=old.length;body.set(old,9);body.set(next,9+old.length);
			return body;
		}finally{if(old)old.fill(0);if(next)next.fill(0);erase();}
	}
	return {fields,erase,sync,collect};
}
