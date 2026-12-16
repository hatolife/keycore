#pragma once
#include <keycore/manager_http_router.hpp>
namespace keycore {
// 復旧と通常変更で同じ手順を使うが、操作名と予約を混用しない。
template<bool Change> struct ManagerOwnerFlow {
	enum Step { Prepare, Begin, Token, Confirm, Commit, Status, Cancel, Count };
	static const char* const* paths(){
		static const char* const names[]={
			Change?"/api/v1/owner-change-prepare":"/api/v1/owner-recovery-prepare",
			Change?"/api/v1/owner-change-begin":"/api/v1/owner-recovery-begin",
			Change?"/api/v1/owner-change-token":"/api/v1/owner-recovery-token",
			Change?"/api/v1/owner-change-confirm":"/api/v1/owner-recovery-confirm",
			Change?"/api/v1/owner-change-commit":"/api/v1/owner-recovery-commit",
			Change?"/api/v1/owner-change-status":"/api/v1/owner-recovery-status",
			Change?"/api/v1/owner-change-cancel":"/api/v1/owner-recovery-cancel"};
		static_assert(sizeof(names)/sizeof(names[0])==Count,"Unexpected owner operation count");
		return names;
	}
	static Step step(const ManagerHttpRequest& r){
		if(r.post){ for(unsigned i=0;i<Count;++i){ if(r.path.equals(paths()[i])){ return static_cast<Step>(i); } } }
		return Count;
	}
	static bool matches(const ManagerHttpRequest& r){ return step(r)!=Count; }
};
}
