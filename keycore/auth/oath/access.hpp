#pragma once
#include <cstdint>
#include "oath_code_cleanup.hpp"
namespace keycore {
enum class OathOutput : std::uint8_t { Display, Copy, PhysicalHid, ManagerHid, Paired };
struct OathOutputPolicy { bool freshAuth=false, physical=false; };
// 信頼済みの内部認証・保存庫・物理入力の各経路で確定し、要求本文から組み立てない。
struct OathEvidence {
	bool unlocked=false, secureOwner=false, freshAuth=false, physical=false, pairedScope=false;
};
inline bool oathOutputAllowed(OathOutput output,const OathOutputPolicy& policy,const OathEvidence& evidence){
	if(!evidence.unlocked || (policy.freshAuth && !evidence.freshAuth) || (policy.physical && !evidence.physical)){ return false; }
	switch(output){
	case OathOutput::Display:
	case OathOutput::Copy: return evidence.secureOwner;
	case OathOutput::PhysicalHid: return evidence.physical;
	case OathOutput::ManagerHid: return evidence.secureOwner && evidence.physical;
	case OathOutput::Paired: return false; // 外部アプリ連携は初期実装では提供しない。
	}
	return false;
}
// 保存レコードの追加制限。既存の出力方式別最低要件を緩和しない。
struct OathRecordPolicy {
	static constexpr std::uint8_t All=0x0f;
	std::uint8_t enabled=All,fresh=0,physical=0;
	bool valid() const{ return !(enabled&~All) && !(fresh&~enabled) && !(physical&~enabled); }
	bool allows(OathOutput output,const OathEvidence& evidence) const{
		const auto index=static_cast<unsigned>(output);
		if(!valid() || index>=4){ return false; }
		const auto bit=std::uint8_t(1u<<index);
		return (enabled&bit) && oathOutputAllowed(output,{bool(fresh&bit),bool(physical&bit)},evidence);
	}
};
// 全項目共通の保守的な取得間隔で、項目別制限も満たす。接続変更や保存庫のロックでリセットしない。
class OathRateLimit {
	bool seen_=false, used_=false, fault_=false;
	std::uint64_t last_=0, granted_=0;
public:
	static constexpr std::uint64_t IntervalMs=5000;
	// 単一実行文脈で使用する。時計の逆行後は再起動まで拒否する。
	bool consume(std::uint64_t now){
		if(seen_ && now<last_){ fault_=true; }
		seen_=true; last_=now;
		if(fault_ || (used_ && now-granted_<IntervalMs)){ return false; }
		used_=true; granted_=now; return true;
	}
};
// 初期構成での取得の唯一の入場点。Grantは固定ID・出力方式・接続/解除世代に拘束する。
// consumeGrantは一回限りの再認証・物理証拠を内部で消費する。liveは同じ対象の生存を副作用確定前にも検査する。
// calculateは出力せず、HOTPでは原子的なカウンター更新を済ませる。公開する前にもう一度生存を検査する。
class OathOutputGate {
	OathRateLimit rate_;
	bool busy_=false;
	struct Release { bool& busy; ~Release(){ busy=false; } };
public:
	OathOutputGate()=default;
	OathOutputGate(const OathOutputGate&)=delete;
	OathOutputGate& operator=(const OathOutputGate&)=delete;
	template<class Grant,class Live,class Calculate> bool get(std::uint64_t id,OathOutput output,const OathOutputPolicy& policy,std::uint64_t now,Grant consumeGrant,Live live,Calculate calculate,std::uint32_t& code){
		if(busy_ || !id || output==OathOutput::Paired){ return false; }
		busy_=true; Release release{busy_};
		OathEvidence evidence;
		if(!consumeGrant(id,output,evidence) || !oathOutputAllowed(output,policy,evidence) || !live(id,output) || !rate_.consume(now)){ return false; }
		std::uint32_t candidate=0; OathCodeCleanup cleanup(candidate);
		if(!calculate(id,candidate) || !live(id,output) || candidate>=100000000){ return false; }
		code=candidate; return true;
	}
};
}
