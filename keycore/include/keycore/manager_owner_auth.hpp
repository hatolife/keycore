#pragma once
#include <keycore/manager_owner_session.hpp>
#include <keycore/manager_attempt_budget.hpp>
namespace keycore {
// ログインと重要操作の再認証で同じ永続試行制限を使用する。呼出しは単一の信頼された実行文脈に限定する。
// nowは単調時計、connectedは検証済みTLSチャネルの生存確認、verifyは資格情報世代に拘束された内部照合処理とする。
template<class Store,class Clock,class Connected,class Verify>
ManagerAttemptResult authenticateOwnerAttempt(ManagerOwnerSession& session,ManagerAttemptBudget<Store>& budget,std::uint64_t channel,std::uint32_t id,Clock now,Connected connected,Verify verify){
	auto guard=[&](){ return connected(channel) && session.pendingAttempt(channel,id,now()); };
	if(!guard()){ return ManagerAttemptResult::Denied; }
	const auto result=budget.attempt(guard,verify);
	if(result==ManagerAttemptResult::Busy){ return result; }
	const bool accepted=result==ManagerAttemptResult::Accepted && guard();
	const bool completed=session.complete(channel,id,accepted,now());
	if(result==ManagerAttemptResult::Accepted && !completed){ return ManagerAttemptResult::Denied; }
	return result;
}
}
