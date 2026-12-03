#pragma once
#include <cstdint>
namespace keycore {
enum class ConfigNotice : std::uint8_t { None=0, SessionWaiting=1, SessionActive=2, SaveWaiting=3, Saving=4, Uncertain=5 };
enum class ConfigNoticeStyle : std::uint8_t { None=0, Rgb=1, Mono=2 };
struct ConfigNoticeFrame { std::uint8_t color=0, brightness=0; };
// LED色番号はボード側で変換する。通知は権限判定に使用しない。
// FIDO・USB等の上位通知に譲る場合はfalseを返し、既存の表示処理を継続する。
inline bool configNoticeFrame(ConfigNotice state,ConfigNoticeStyle style,std::uint32_t now,bool higherPriority,ConfigNoticeFrame& out){
	out={};
	if(higherPriority || style==ConfigNoticeStyle::None || state==ConfigNotice::None){ return false; }
	if(style!=ConfigNoticeStyle::Rgb && style!=ConfigNoticeStyle::Mono){ return false; }
	std::uint8_t color=0;
	bool on=false;
	switch(state){
	case ConfigNotice::SessionWaiting: color=1; on=now%1000u<250u; break;
	case ConfigNotice::SessionActive: color=1; on=now%2000u<100u; break;
	case ConfigNotice::SaveWaiting: color=2; on=now%1000u<150u || (now%1000u>=300u && now%1000u<450u); break;
	case ConfigNotice::Saving: color=2; on=now%400u<200u; break;
	case ConfigNotice::Uncertain: color=3; on=now%1000u<100u || (now%1000u>=200u && now%1000u<300u) || (now%1000u>=400u && now%1000u<500u); break;
	default: return false;
	}
	if(on){ if(style==ConfigNoticeStyle::Mono){ color=4; } out={color,4}; }
	return true;
}
}
