#pragma once
#include "runtime.hpp"
namespace ss44 {
// 明示選択された評価版だけにF13/F14の試験割当を追加する。通常版の配列・保存画像は変更しない。
inline const InputExtensionDefaults& previewInputExtensions(){
	using namespace keycore;
	static const ComboRule combos[]={{(std::uint64_t{1}<<1)|(std::uint64_t{1}<<KeysPerSide),1,key(104)}};
	static const MacroStep steps[]={{MacroOp::Press,105},{MacroOp::Wait,0,0,20},{MacroOp::Release,105}};
	static const InputExtensionDefaults defaults{combos,1,30,KeysPerSide+1,steps,3};
	return defaults;
}
}
