#pragma once
#include <keyboard_hid.hpp>
namespace keycore {
// Report Protocol用の修飾8bitとUsage 0x00〜0xdfのビットマップ。Boot Protocolは既存6KROを使用する。
using NkroReport=std::array<std::uint8_t,29>;
inline NkroReport nkroReport(const Hid& hid){
	NkroReport out{}; out[0]=hid.report().mods;
	for(unsigned usage=4;usage<0xe0;++usage){ if(hid.pressed(static_cast<std::uint8_t>(usage))){ out[1+usage/8]|=static_cast<std::uint8_t>(1u<<(usage%8)); } }
	return out;
}
// 既存Bootレポートを明示的な8バイトに変換する。構造体のパディングには依存しない。
inline std::array<std::uint8_t,8> bootKeyboardReport(const Hid& hid){
	const auto r=hid.report(); std::array<std::uint8_t,8> out{}; out[0]=r.mods;
	for(std::size_t i=0;i<r.keys.size();++i){ out[i+2]=r.keys[i]; }
	return out;
}
}
