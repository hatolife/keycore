#pragma once
#include "manager_client_registry.hpp"
#include "../secret/manager_owner_log.hpp"
#include <type_traits>
namespace keycore {
// Logは独立アンカー付きの真正な最新画像を提供する。模擬ログは評価専用とする。
// 初回画像の確定は所有者の信頼済み初期登録へ統合する。Emptyを自動初期化しない。
template<std::size_t Slots,class Log> class ManagerClientRegistryStore {
	using Registry=ManagerClientRegistry<Slots>;
public:
	using Image=typename Registry::Image;
private:
	static_assert(std::is_same<Image,typename Log::Payload>::value,"invalid log payload");
	Log& log_;
	bool fault_=false;
	template<class Guard,class Change> OwnerLogWrite update(Guard guard,Change change){
		if(!guard()){ return OwnerLogWrite::Denied; }
		Image before{},after{};
		if(!load(before)){ return OwnerLogWrite::Failed; }
		if(!change(before,after)){ return OwnerLogWrite::Denied; }
		if(!guard()){ return OwnerLogWrite::Denied; }
		const auto result=log_.append(&before,after,guard);
		if(result==OwnerLogWrite::Uncertain){ fault_=true; }
		return result;
	}
public:
	explicit ManagerClientRegistryStore(Log& log):log_(log){}
	ManagerClientRegistryStore(const ManagerClientRegistryStore&)=delete;
	ManagerClientRegistryStore& operator=(const ManagerClientRegistryStore&)=delete;
	bool load(Image& out){
		if(fault_){ return false; }
		Image image{};
		if(log_.load(image)!=OwnerLogState::Ready || !Registry::valid(image)){ fault_=true; return false; }
		out=image; return true;
	}
	// Guardは対象を固定した所有者再認証・共通排他・解除の生存を検査する内部処理とする。
	template<class Guard> OwnerLogWrite add(const ManagerClientFingerprint& fingerprint,ManagerClientResource resource,std::uint64_t record,Guard guard){
		return update(guard,[&](const Image& before,Image& after){ return Registry::add(before,fingerprint,resource,record,after); });
	}
	template<class Guard> OwnerLogWrite revoke(std::uint64_t client,Guard guard){ return update(guard,[&](const Image& before,Image& after){ return Registry::revoke(before,client,after); }); }
};
}
