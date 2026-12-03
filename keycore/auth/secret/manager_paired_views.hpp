#pragma once
#include "manager_paired_log.hpp"
namespace keycore {
// 片側の比較交換をペア全体の比較交換へ変換する。初回登録は必ず別の一括確定経路を使用する。
// Pairは単一実行文脈で排他所有し、両Viewを同じインスタンスに接続する。
template<class Pair,class Image,class PairImage,Image PairImage::*Member> class ManagerPairedView {
	Pair& pair_;
public:
	using Payload=Image;
	explicit ManagerPairedView(Pair& pair):pair_(pair){}
	ManagerPairedView(const ManagerPairedView&)=delete;
	ManagerPairedView& operator=(const ManagerPairedView&)=delete;
	OwnerLogState load(Payload& out){
		PairImage current; const auto state=pair_.load(current);
		if(state==OwnerLogState::Ready){ out=current.*Member; }
		return state;
	}
	template<class Guard> OwnerLogWrite append(const Payload* expected,const Payload& next,Guard guard){
		if(pair_.commitUncertain()){ return OwnerLogWrite::Uncertain; }
		if(!expected){ return OwnerLogWrite::Denied; }
		if(!guard()){ return OwnerLogWrite::Denied; }
		PairImage current; const auto state=pair_.load(current);
		if(state==OwnerLogState::Fault){ return OwnerLogWrite::Failed; }
		if(state!=OwnerLogState::Ready || current.*Member!=*expected){ return OwnerLogWrite::Conflict; }
		auto candidate=current; candidate.*Member=next;
		return pair_.append(&current,candidate,guard);
	}
};
template<class Pair> using ManagerPairedOwnerView=ManagerPairedView<Pair,decltype(Pair::Payload::owner),typename Pair::Payload,&Pair::Payload::owner>;
template<class Pair> using ManagerPairedDataView=ManagerPairedView<Pair,decltype(Pair::Payload::data),typename Pair::Payload,&Pair::Payload::data>;
}
