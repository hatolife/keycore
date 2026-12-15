#pragma once
#include "manager_owner_anchored_log.hpp"
#include <keycore/recovery_device_id.hpp>
namespace keycore {
// 個体ID専用の認証済み記録。別用途の保存領域・鍵・アンカーを共用しない。
// Virginは信頼済み製造状態を返し、空ログだけを未初期化の証拠にしない。
template<std::size_t Page,class Backend,class Auth,class Anchor,class Virgin> class RecoveryDeviceIdAnchoredStore {
	using Log=ManagerOwnerAnchoredLog<20,Page,Backend,Auth,Anchor>;
	using Payload=typename Log::Payload;
	Log& log_;
	Virgin virgin_;
	bool observed_=false,fault_=false;
	static bool decode(RecoveryDeviceId& out,const Payload& image){
		out={};
		if(image[0]!='K' || image[1]!='C' || image[2]!='D' || image[3]!=1){ return false; }
		RecoveryDeviceId candidate; std::copy_n(image.begin()+4,candidate.bytes.size(),candidate.bytes.begin());
		if(!candidate.valid()){ return false; }
		out=candidate; return true;
	}
public:
	RecoveryDeviceIdAnchoredStore(Log& log,Virgin virgin):log_(log),virgin_(virgin){}
	RecoveryDeviceIdAnchoredStore(const RecoveryDeviceIdAnchoredStore&)=delete;
	RecoveryDeviceIdAnchoredStore& operator=(const RecoveryDeviceIdAnchoredStore&)=delete;
	bool faulted() const{ return fault_; }
	// 呼出し側は読取り・初期化を単一実行文脈で排他所有する。
	RecoveryDeviceIdState read(RecoveryDeviceId& out){
		using S=RecoveryDeviceIdState;
		out={}; if(fault_){ return S::Invalid; }
		Payload image{};
		switch(log_.load(image)){
			case OwnerLogState::Empty: if(!observed_ && virgin_()){ return S::Virgin; } break;
			case OwnerLogState::Ready: if(decode(out,image)){ observed_=true; return S::Ready; } break;
			default: break;
		}
		fault_=true; return S::Invalid;
	}
	// 既存IDの置換・削除APIを提供しない。確定不明後は新しいインスタンスで信頼済み記録を再確認する。
	template<class Guard> bool writeInitial(const RecoveryDeviceId& id,Guard guard){
		if(fault_ || !id.valid() || !guard()){ return false; }
		RecoveryDeviceId current;
		if(read(current)!=RecoveryDeviceIdState::Virgin){ return false; }
		Payload image{}; image[0]='K'; image[1]='C'; image[2]='D'; image[3]=1;
		std::copy(id.bytes.begin(),id.bytes.end(),image.begin()+4);
		const auto result=log_.append(nullptr,image,[&](){ return guard() && virgin_(); });
		if(result==OwnerLogWrite::Saved){ observed_=true; return true; }
		if(result==OwnerLogWrite::Uncertain || result==OwnerLogWrite::Conflict){ fault_=true; }
		return false;
	}
};
}
