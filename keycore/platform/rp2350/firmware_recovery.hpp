#pragma once
#include <array>
#include <cstdint>
#include <cstddef>

namespace keycore { namespace rp2350 {
// 0093。読取り済みの24ビット3重化グループを評価する。実アドレスの選択・書込みは行わない。
struct RollbackFloor {
	std::uint16_t minimum=0, bits=0;
	bool valid() const{ return bits && bits%24==0 && minimum && minimum<bits; }
};

template<std::size_t N>
bool readRollbackFloor(const std::array<std::array<std::uint32_t,3>,N>& groups,RollbackFloor& out){
	static_assert(N>0 && N<=4095/3,"invalid group count");
	out={};
	std::uint16_t version=0;
	for(std::size_t i=0;i<N;++i){
		const auto& rows=groups[i];
		// 部分書込みや読出し不一致の疑いがある場合は自動復旧しない。
		if(rows[0]!=rows[1] || rows[0]!=rows[2] || rows[0]>0xffffffu){ return false; }
		auto value=rows[0];
		if(value && i && groups[i-1][0]!=0xffffffu){ return false; }
		// ROMと同じく穴の個数ではなく、立っている最上位ビットで下限を判定する。
		while(value){ ++version; value>>=1; }
	}
	if(!version || version>=N*24){ return false; }
	out={version,static_cast<std::uint16_t>(N*24)};
	return true;
}

// 以下は署名・対象・信頼鍵・現在の失効状態まで再検証されたスロットの記録だけを入力とする。
// rollbackは署名済みROM版。通常版のmajor.minorだけでは代用できない。
struct BankImage {
	std::array<std::uint8_t,32> hash{};
	std::uint32_t version=0;
	std::uint16_t rollback=0;
	std::uint8_t slot=0;
	bool valid(RollbackFloor f) const{
		return slot<2 && hash!=decltype(hash){} && version && rollback && rollback<f.bits;
	}
};
inline bool operator==(const BankImage& a,const BankImage& b){
	return a.slot==b.slot && a.version==b.version && a.rollback==b.rollback && a.hash==b.hash;
}
enum class BootPhase:std::uint8_t { Stable, Prepared, Trying, Confirming };
struct BootRecord {
	BootPhase phase{};
	BankImage current{}, next{};
};
enum class BootAction:std::uint8_t { Stop, Current, TryOnce, ResolveFloor };
struct BootPlan {
	BootAction action{};
	BootRecord record{};
};

// 電断後に保護された最新の記録から判定する。recordの条件付き更新・再読出しが成功するまで
// 返却した起動先を実行しない。結果不明時は必ず先頭から再判定する。
class FirmwareRecovery {
	using Banks=std::array<BankImage,2>;
	static bool pair(const BootRecord& record,RollbackFloor f){
		const auto& a=record.current;
		const auto& b=record.next;
		return a.valid(f) && b.valid(f) && a.slot!=b.slot && a.hash!=b.hash &&
			b.version>a.version && b.rollback>a.rollback;
	}
	static BootPlan stable(const BankImage& image){
		return {BootAction::Current,{BootPhase::Stable,image,{}}};
	}
public:
	static BootPlan boot(const BootRecord& record,RollbackFloor floor,const Banks& checked){
		const auto& a=record.current;
		const auto& b=record.next;
		if(!floor.valid() || !a.valid(floor)){ return {}; }
		if(record.phase==BootPhase::Confirming){
			// 確定開始後は、版下限が旧・途中・新のいずれでも旧版を選ばない。
			if(!pair(record,floor) || !(b==checked[b.slot]) ||
				floor.minimum<a.rollback || floor.minimum>b.rollback){ return {}; }
			return floor.minimum==b.rollback?stable(b):BootPlan{BootAction::ResolveFloor,record};
		}
		if(a.rollback!=floor.minimum || !(a==checked[a.slot])){ return {}; }
		switch(record.phase){
		case BootPhase::Stable:
			return b==BankImage{}?stable(a):BootPlan{};
		case BootPhase::Prepared:
			if(!pair(record,floor)){ return {}; }
			if(!(b==checked[b.slot])){ return stable(a); }
			return {BootAction::TryOnce,{BootPhase::Trying,a,b}};
		case BootPhase::Trying:
			return pair(record,floor)?stable(a):BootPlan{};
		default: return {};
		}
	}
	static bool confirm(const BootRecord& record,RollbackFloor floor,const Banks& checked,
			const BankImage& running,bool selfTest,BootRecord& result){
		const bool ok=selfTest && record.phase==BootPhase::Trying && floor.valid() &&
			pair(record,floor) && record.current.rollback==floor.minimum && record.next==running &&
			checked[running.slot]==running && checked[record.current.slot]==record.current;
		result=ok?BootRecord{BootPhase::Confirming,record.current,record.next}:BootRecord{};
		return ok;
	}
};
} }
