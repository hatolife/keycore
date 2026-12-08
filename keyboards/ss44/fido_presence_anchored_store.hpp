#pragma once
#include "fido_presence_record.hpp"
#include <manager_owner_anchored_log.hpp>
namespace ss44 {
// 起動時にも利用できる個体・用途専用MACと独立アンカーが必須。製品の領域割当や鍵管理は別途行う。
// 空のLogを未登録とみなさず、起動復元に失敗した場合は通常の物理承認へ暗黙復帰しない。
template<std::size_t Page,class Backend,class Auth,class Anchor,class Virgin> class FidoPresenceAnchoredStore {
	using Log=keycore::ManagerOwnerAnchoredLog<16,Page,Backend,Auth,Anchor>;
	using S=keycore::OwnerLogState;
	using W=keycore::OwnerLogWrite;
	Log& log_;
	Virgin virgin_;
	bool fault_=false;
	W result(W r){ if(r==W::Uncertain){ fault_=true; } return r; }
public:
	FidoPresenceAnchoredStore(Log& log,Virgin virgin):log_(log),virgin_(virgin){}
	FidoPresenceAnchoredStore(const FidoPresenceAnchoredStore&)=delete;
	FidoPresenceAnchoredStore& operator=(const FidoPresenceAnchoredStore&)=delete;
	bool faulted() const{ return fault_; }
	// 失敗時はoutを変更しない。呼出し側は検証成功まで承認入力源を構成しない。
	template<class Guard> bool load(FidoPresenceConfig& out,std::uint32_t settingKeys,Guard guard){
		if(fault_ || !guard()){ return false; }
		FidoPresenceRecord image{}; const auto state=log_.load(image);
		if(state==S::Fault){ fault_=true; return false; }
		if(state!=S::Ready){ return false; }
		FidoPresenceConfig next;
		if(!decodeFidoPresence(next,image.data(),image.size(),settingKeys)){ fault_=true; return false; }
		if(!guard()){ return false; }
		out=next; return true;
	}
	// 真正な製造状態・明示登録操作が必要。既存記録の消失時に既定値を再登録しない。
	template<class Guard> W provisionDefault(std::uint32_t settingKeys,Guard guard){
		if(fault_){ return W::Uncertain; }
		if(!guard() || !virgin_()){ return W::Denied; }
		FidoPresenceRecord next{}; if(!encodeFidoPresence(next,{},settingKeys)){ return W::Failed; }
		return result(log_.append(nullptr,next,[&](){ return guard() && virgin_(); }));
	}
	// 期待現用方針と真正な最新記録が一致する場合だけ更新する。guardは共有排他・所有者・入力停止を再確認する。
	template<class Guard> W replace(const FidoPresenceConfig& expected,const FidoPresenceConfig& next,std::uint32_t settingKeys,Guard guard){
		if(fault_){ return W::Uncertain; }
		if(!guard()){ return W::Denied; }
		FidoPresenceRecord before{},after{};
		if(!encodeFidoPresence(before,expected,settingKeys) || !encodeFidoPresence(after,next,settingKeys)){ return W::Failed; }
		FidoPresenceRecord current{}; FidoPresenceConfig decoded;
		if(log_.load(current)!=S::Ready || !decodeFidoPresence(decoded,current.data(),current.size(),settingKeys)){ fault_=true; return W::Failed; }
		if(!guard()){ return W::Denied; }
		if(current!=before){ return W::Conflict; }
		return result(log_.append(&before,after,guard));
	}
};
}
