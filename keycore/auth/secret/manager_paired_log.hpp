#pragma once
#include "manager_owner_anchored_log.hpp"
namespace keycore {
// 2領域の最新記録を不可分に確定するアンカー。各領域の連番とMACは独立する。
struct ManagerPairAnchor { OwnerAnchor owner{},data{}; };
inline bool operator==(const ManagerPairAnchor& a,const ManagerPairAnchor& b){ return a.owner==b.owner && a.data==b.data; }
// Anchorはペア全体の耐電源断・巻戻し拒否CASを提供する。独立した2回の通常Flash更新で代用しない。
// Backend・Authは領域ごとに独立する。呼出しは単一実行文脈で排他・非再入とする。
template<std::size_t OwnerN,std::size_t DataN,std::size_t Page,class OwnerBackend,class OwnerAuth,class DataBackend,class DataAuth,class Anchor> class ManagerPairedLog {
	// 既存ログの準備処理を再利用する。ここでのSavedは内部候補の準備のみを示し、外部へ返さない。
	struct StagingAnchor {
		const OwnerAnchor& before; OwnerAnchor& after;
		bool load(OwnerAnchor& out){ out=before; return true; }
		template<class Guard> OwnerAnchorWrite replace(const OwnerAnchor& expected,const OwnerAnchor& next,Guard guard){
			if(!(expected==before) || !(after==before) || before.revision==0xffffffffu || next.revision!=before.revision+1){ return OwnerAnchorWrite::Conflict; }
			if(!guard()){ return OwnerAnchorWrite::Denied; }
			after=next; return OwnerAnchorWrite::Saved;
		}
	};
	using OwnerLog=ManagerOwnerAnchoredLog<OwnerN,Page,OwnerBackend,OwnerAuth,StagingAnchor>;
	using DataLog=ManagerOwnerAnchoredLog<DataN,Page,DataBackend,DataAuth,StagingAnchor>;
	OwnerBackend& ownerBackend_; OwnerAuth& ownerAuth_; DataBackend& dataBackend_; DataAuth& dataAuth_; Anchor& anchor_;
	bool fault_=false,uncertain_=false;
public:
	struct Payload { typename OwnerLog::Payload owner{}; typename DataLog::Payload data{}; };
	ManagerPairedLog(OwnerBackend& o,OwnerAuth& oa,DataBackend& d,DataAuth& da,Anchor& a):ownerBackend_(o),ownerAuth_(oa),dataBackend_(d),dataAuth_(da),anchor_(a){}
	ManagerPairedLog(const ManagerPairedLog&)=delete;
	ManagerPairedLog& operator=(const ManagerPairedLog&)=delete;
private:
	OwnerLogState fail(){ fault_=true; return OwnerLogState::Fault; }
	OwnerLogState scan(Payload& out,ManagerPairAnchor& before){
		if(fault_ || !anchor_.load(before) || (!before.owner.revision)!=(!before.data.revision)){ return fail(); }
		ManagerPairAnchor after=before; StagingAnchor o{before.owner,after.owner},d{before.data,after.data};
		OwnerLog owner(ownerBackend_,ownerAuth_,o); DataLog data(dataBackend_,dataAuth_,d); Payload candidate;
		const auto os=owner.load(candidate.owner),ds=data.load(candidate.data);
		if(os!=ds || os==OwnerLogState::Fault){ return fail(); }
		if(os==OwnerLogState::Ready){ out=candidate; }
		return os;
	}
public:
	// 両方の認証済み最新画像を確認できた場合のみ公開する。半登録や破損はVirginにしない。
	OwnerLogState load(Payload& out){ ManagerPairAnchor before; return scan(out,before); }
	// データ側も認証してから所有者画像だけを返す。失敗時は出力を変更しない。
	OwnerLogState loadOwner(typename OwnerLog::Payload& out){
		ManagerPairAnchor before;
		if(fault_ || !anchor_.load(before) || (!before.owner.revision)!=(!before.data.revision)){ return fail(); }
		ManagerPairAnchor after=before; StagingAnchor o{before.owner,after.owner},d{before.data,after.data};
		OwnerLog owner(ownerBackend_,ownerAuth_,o); DataLog data(dataBackend_,dataAuth_,d);
		typename OwnerLog::Payload candidate; bool ignored=false;
		const auto os=owner.load(candidate),ds=data.matches(nullptr,ignored);
		if(os!=ds || os==OwnerLogState::Fault){ return fail(); }
		if(os==OwnerLogState::Ready){ out=candidate; }
		return os;
	}
	bool commitUncertain() const{ return uncertain_; }
	// 初回は信頼済み製造状態をguardで別途確認する。通常更新では指定したペアとの比較交換を行う。
	// 画像の意味・資格情報/DEK/データ世代の検証とリース消去は上位処理の責務とする。
	template<class Guard> OwnerLogWrite append(const Payload* expected,const Payload& next,Guard guard){
		if(expected){ return appendParts(&expected->owner,&expected->data,next.owner,next.data,guard); }
		return appendParts(nullptr,nullptr,next.owner,next.data,guard);
	}
	// 既存の独立した画像を借用し、ペア画像を組み立てず同じCASを行う。
	template<class Guard> OwnerLogWrite appendParts(const typename OwnerLog::Payload* oldOwner,const typename DataLog::Payload* oldData,const typename OwnerLog::Payload& nextOwner,const typename DataLog::Payload& nextData,Guard guard){
		if(fault_){ if(uncertain_){ return OwnerLogWrite::Uncertain; } return OwnerLogWrite::Failed; }
		if(!guard() || (!oldOwner)!=(!oldData)){ return OwnerLogWrite::Denied; }
		ManagerPairAnchor before;
		if(!anchor_.load(before) || (!before.owner.revision)!=(!before.data.revision)){ fail(); return OwnerLogWrite::Failed; }
		ManagerPairAnchor after=before; StagingAnchor o{before.owner,after.owner},d{before.data,after.data};
		// 両領域を認証してから比較結果を使用する。期待画像の複製は不要。
		bool ownerMatches=false,dataMatches=false;
		OwnerLog owner(ownerBackend_,ownerAuth_,o); DataLog data(dataBackend_,dataAuth_,d);
		const auto os=owner.matches(oldOwner,ownerMatches),ds=data.matches(oldData,dataMatches);
		if(os!=ds || os==OwnerLogState::Fault){ fail(); return OwnerLogWrite::Failed; }
		if(!ownerMatches || !dataMatches){ return OwnerLogWrite::Conflict; }
		const bool changeOwner=!oldOwner || *oldOwner!=nextOwner,changeData=!oldData || *oldData!=nextData;
		if(!changeOwner && !changeData){ if(!guard()){ return OwnerLogWrite::Denied; } return OwnerLogWrite::Saved; }
		if((changeOwner && before.owner.revision==0xffffffffu) || (changeData && before.data.revision==0xffffffffu)){ return OwnerLogWrite::Full; }
		if(changeOwner){ const auto r=owner.append(oldOwner,nextOwner,[&](){ return guard(); }); if(r!=OwnerLogWrite::Saved){ return r; } }
		if(changeData){ const auto r=data.append(oldData,nextData,[&](){ return guard(); }); if(r!=OwnerLogWrite::Saved){ return r; } }
		if(!guard()){ return OwnerLogWrite::Denied; }
		// 2領域の読戻し後にペアを1回だけ確定する。準備中の画像を読み出しに使用しない。
		switch(anchor_.replace(before,after,[&](){ return guard(); })){
		case OwnerAnchorWrite::Saved: return OwnerLogWrite::Saved;
		case OwnerAnchorWrite::Conflict: fault_=true; return OwnerLogWrite::Conflict;
		case OwnerAnchorWrite::Denied: return OwnerLogWrite::Denied;
		case OwnerAnchorWrite::Failed: return OwnerLogWrite::Failed;
		default: fault_=uncertain_=true; return OwnerLogWrite::Uncertain;
		}
	}
};
}
