#pragma once
#include <cstdint>
namespace keycore {
enum class ConfigNotice : std::uint8_t { None=0, SessionWaiting=1, SessionActive=2, SaveWaiting=3, Saving=4, Uncertain=5 };
enum class ConfigNoticeStyle : std::uint8_t { None=0, Rgb=1, Mono=2 };
struct ConfigNoticeFrame { std::uint8_t color=0, brightness=0; };
struct ConfigNoticePolicy {
	ConfigNoticeStyle style=ConfigNoticeStyle::None;
	std::uint8_t brightness=4, sessionColor=1, saveColor=2, uncertainColor=3;
	std::uint16_t periodPercent=100;
	bool valid() const{
		return static_cast<unsigned>(style)<=2 && brightness>=1 && brightness<=15 && sessionColor>=1 && sessionColor<=4 && saveColor>=1 && saveColor<=4 && uncertainColor>=1 && uncertainColor<=4 && sessionColor!=saveColor && sessionColor!=uncertainColor && saveColor!=uncertainColor && periodPercent>=50 && periodPercent<=200;
	}
};
class ManagerConfigNotice;
// 単一実行文脈で使用する。設定変更は保護設定サービスに限定し、通知は許可証拠にしない。
class ConfigNoticeSettings {
	ConfigNoticePolicy policy_;
	friend class ManagerConfigNotice;
public:
	explicit ConfigNoticeSettings(ConfigNoticeStyle style){ policy_.style=style; if(!policy_.valid()){ policy_={}; } }
	ConfigNoticeSettings(const ConfigNoticeSettings&)=delete;
	ConfigNoticeSettings& operator=(const ConfigNoticeSettings&)=delete;
	ConfigNoticePolicy policy() const{ return policy_; }
};
// LED色番号はボード側で変換する。上位通知に譲る場合はfalseを返す。
inline bool configNoticeFrame(ConfigNotice state,const ConfigNoticePolicy& p,std::uint32_t now,bool higherPriority,ConfigNoticeFrame& out){
	out={};
	if(higherPriority || !p.valid() || p.style==ConfigNoticeStyle::None || state==ConfigNotice::None){ return false; }
	auto phase=[&](std::uint32_t period){ const auto scaled=period*p.periodPercent/100u; return (now%scaled)*100u/p.periodPercent; };
	std::uint8_t color=0;
	bool on=false;
	switch(state){
	case ConfigNotice::SessionWaiting: color=p.sessionColor; on=phase(1000u)<250u; break;
	case ConfigNotice::SessionActive: color=p.sessionColor; on=phase(2000u)<100u; break;
	case ConfigNotice::SaveWaiting: { const auto t=phase(1000u); color=p.saveColor; on=t<150u || (t>=300u && t<450u); break; }
	case ConfigNotice::Saving: color=p.saveColor; on=phase(400u)<200u; break;
	case ConfigNotice::Uncertain: { const auto t=phase(1000u); color=p.uncertainColor; on=t<100u || (t>=200u && t<300u) || (t>=400u && t<500u); break; }
	default: return false;
	}
	if(on){ if(p.style==ConfigNoticeStyle::Mono){ color=4; } out={color,p.brightness}; }
	return true;
}
inline bool configNoticeFrame(ConfigNotice state,ConfigNoticeStyle style,std::uint32_t now,bool higherPriority,ConfigNoticeFrame& out){
	ConfigNoticePolicy p; p.style=style; return configNoticeFrame(state,p,now,higherPriority,out);
}
}
