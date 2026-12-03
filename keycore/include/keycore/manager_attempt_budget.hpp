#pragma once
#include <cstdint>
namespace keycore {
struct ManagerAttemptRecord {
	std::uint32_t credentialGeneration=0, revision=0;
	std::uint8_t remaining=0;
};
inline bool operator==(const ManagerAttemptRecord& a,const ManagerAttemptRecord& b){ return a.credentialGeneration==b.credentialGeneration && a.revision==b.revision && a.remaining==b.remaining; }
enum class ManagerVerifyResult { Match, Mismatch, Error };
enum class ManagerAttemptResult { Accepted, Rejected, Exhausted, Denied, Busy, StorageError, VerifyError };
// Storeは検証済み最新レコードの読取りと、耐電源断の原子的な比較交換を提供する。消失・破損・結果不確定を初期状態に戻してはならない。
// 登録・復旧・認証変更は別の排他的処理とし、同じ永続領域の資格情報世代に拘束する。
template<class Store> class ManagerAttemptBudget {
	Store& store_;
	const std::uint8_t limit_;
	bool active_=false, fault_=false;
	struct Release { bool& active; ~Release(){ active=false; } };
	ManagerAttemptResult storageError(){ fault_=true; return ManagerAttemptResult::StorageError; }
public:
	ManagerAttemptBudget(Store& store,std::uint8_t limit):store_(store),limit_(limit){}
	ManagerAttemptBudget(const ManagerAttemptBudget&)=delete;
	ManagerAttemptBudget& operator=(const ManagerAttemptBudget&)=delete;
	bool faulted() const{ return fault_; }
	// 照合より先に試行回数を永続化する。中断・照合異常でも返却しない。
	template<class Guard,class Verify> ManagerAttemptResult attempt(Guard guard,Verify verify){
		if(active_){ return ManagerAttemptResult::Busy; }
		if(fault_){ return ManagerAttemptResult::StorageError; }
		active_=true; Release release{active_};
		if(!guard()){ return ManagerAttemptResult::Denied; }
		ManagerAttemptRecord before{};
		if(!limit_ || !store_.load(before) || !before.credentialGeneration || !before.revision || before.remaining>limit_){ return storageError(); }
		if(!before.remaining){ return ManagerAttemptResult::Exhausted; }
		// 照合後の成功記録も含めて世代番号が周回しないことを保証する。
		if(before.revision>=0xfffffffeu){ return storageError(); }
		auto reserved=before; ++reserved.revision; --reserved.remaining;
		if(!guard()){ return ManagerAttemptResult::Denied; }
		if(!store_.replace(before,reserved)){ return storageError(); }
		if(!guard()){ return ManagerAttemptResult::Denied; }
		const auto result=verify(reserved.credentialGeneration);
		if(result==ManagerVerifyResult::Mismatch){ return ManagerAttemptResult::Rejected; }
		if(result!=ManagerVerifyResult::Match){ return ManagerAttemptResult::VerifyError; }
		if(!guard()){ return ManagerAttemptResult::Denied; }
		auto restored=reserved; ++restored.revision; restored.remaining=limit_;
		if(!store_.replace(reserved,restored)){ return storageError(); }
		if(!guard()){ return ManagerAttemptResult::Denied; }
		return ManagerAttemptResult::Accepted;
	}
};
}
