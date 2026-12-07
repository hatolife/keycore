#pragma once
#include "runtime.hpp"
namespace ss44 {
// 明示選択した評価版だけに右側One Shot Shiftと基本レイヤーのF15置換を追加する。
inline const InterpretExtensionDefaults& previewInterpretExtensions(){
	using namespace keycore;
	static const OneShotTrigger triggers[]={{KeysPerSide+8,2,0,1000}};
	static const KeyOverrideRule rules[]={{11,2,0,2,106,0,1}};
	static const InterpretExtensionDefaults defaults{triggers,1,rules,1};
	return defaults;
}
}
