#pragma once
#include "manager_credential.hpp"
#include <keycore/manager_owner_auth.hpp>
#include <algorithm>
namespace keycore {
// 本体内部の照合専用。資格情報と試行回数の保存領域は排他所有し、通信から直接このAPIを公開しない。
// wrappingは明示的な保存庫解除または所有者変更時の再ラップにのみ使用する。入力と出力のバッファは重複させない。
template<class Store,class Clock,class Connected>
ManagerAttemptResult authenticateManagerCredential(ManagerOwnerSession& session,ManagerAttemptBudget<Store>& budget,std::uint64_t channel,std::uint32_t id,Clock now,Connected connected,const ManagerCredential& record,const std::uint8_t* password,std::size_t size,SecretBuffer<32>* wrapping=nullptr){
	if(wrapping){ wrapping->clear(); }
	SecretBuffer<32> candidate;
	const auto result=authenticateOwnerAttempt(session,budget,channel,id,now,connected,[&](std::uint32_t generation){
		if(wrapping){ return verifyManagerCredential(record,generation,password,size,&candidate); }
		return verifyManagerCredential(record,generation,password,size);
	});
	if(result!=ManagerAttemptResult::Accepted){ return result; }
	if(!connected(channel) || !session.authenticated(channel,now())){ session.lock(); return ManagerAttemptResult::Denied; }
	if(wrapping){ std::copy_n(candidate.data(),candidate.size(),wrapping->data()); }
	return result;
}
}
