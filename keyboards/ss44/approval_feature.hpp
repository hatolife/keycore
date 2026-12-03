#pragma once
#include "config_approval_flow.hpp"
#include <save_transfer_gate.hpp>
namespace ss44 {
// 通常設定HIDと承認付き保存を単一応答に集約する。Flash実行は外側タスクに限定する。
template<class Normal,class Flow,class Completion> class ApprovalFeature {
	using Evidence=keycore::ApprovedSaveEvidence;
	using State=keycore::SaveState;
	Normal& normal_;
	Flow& flow_;
	keycore::SaveTransferGate<Completion> gate_;
	const std::uint32_t board_;
	const keycore::ConfigGestureSpec entry_;
	const std::uint8_t source_;
	keycore::ConfigGestureSpec approval_;
	std::uint8_t style_;
	void (*const history_)(keycore::ConfigPacket&);
	std::uint8_t (*const historyEntry_)(const keycore::ConfigPacket&,keycore::ConfigPacket&);
	keycore::ConfigPacket response_{};
	std::uint32_t receipt_=0,session_=0;
	bool pending_=false,tracked_=false,locked_=false;
	State receiptState_=State::Idle;
	State result() const{ if(tracked_ || flow_.state()==State::CommitUncertain){ return flow_.state(); } return receiptState_; }
	static std::uint8_t wire(State state){
		switch(state){
		case State::Idle: return 0;
		case State::Pending: return 1;
		case State::Saved: return 2;
		case State::Unchanged: return 3;
		case State::Denied: return 4;
		case State::Busy: return 5;
		case State::Expired: return 6;
		case State::Conflict: return 7;
		case State::Invalid: return 8;
		case State::StorageError: return 9;
		case State::CommitUncertain: return 10;
		}
		return 9;
	}
public:
	ApprovalFeature(Normal& normal,Flow& flow,Completion& completion,std::uint32_t board,keycore::ConfigGestureSpec entry={},keycore::ConfigGestureSpec approval={},void (*history)(keycore::ConfigPacket&)=nullptr,std::uint8_t (*historyEntry)(const keycore::ConfigPacket&,keycore::ConfigPacket&)=nullptr,std::uint8_t source=0,std::uint8_t style=0):normal_(normal),flow_(flow),gate_(completion,board),board_(board),entry_(entry),source_(source),approval_(approval),style_(style),history_(history),historyEntry_(historyEntry){}
	// 保護設定の適用後に診断情報も更新する。HID要求からは呼ばない。
	void configureApproval(keycore::ConfigGestureSpec spec,std::uint8_t style=0){ reset(); approval_=spec; style_=style; }
	void reset(){ normal_.reset(); if(tracked_){ receiptState_=flow_.state(); if(receiptState_==State::Pending){ receiptState_=State::Denied; } tracked_=false; } flow_.reset(); gate_.reset(); pending_=locked_=false; response_={}; }
	bool takeLock(){ const bool value=locked_; locked_=false; return value; }
	std::uint32_t pendingReceipt(std::uint32_t session) const{ if(!pending_ && session && session==session_ && tracked_ && flow_.state()==State::Pending){ return receipt_; } return 0; }
	bool set(const std::uint8_t* data,std::size_t size,const Evidence& e,bool allowed,bool idle,bool saveAllowed,bool readAllowed){
		gate_.reset();
		if(!data || size!=response_.size() || pending_){ reset(); return false; }
		// 実接続の世代失効はボード側が処理済み。初回要求で成立済み物理承認を消さない。
		if(session_!=e.context.usb){ receipt_=0; receiptState_=State::Idle; tracked_=false; session_=e.context.usb; }
		keycore::ConfigPacket p{}; std::copy_n(data,size,p.begin());
		response_={}; pending_=true; response_[0]=1; response_[1]=p[1]; response_[2]=p[2];
		if(p[0]!=1){ response_[3]=1; return true; }
		if(p[3]){ response_[3]=2; return true; }
		if(p[1]==21 || p[1]==22){
			if(!historyEntry_){ response_[3]=3; return true; }
			if(!readAllowed){ response_[3]=4; return true; }
			response_[3]=historyEntry_(p,response_);
			if(response_[3]){ std::fill(response_.begin()+4,response_.end(),0); }
			return true;
		}
		if(p[1]==20){
			for(std::size_t i=4;i<p.size();++i){ if(p[i]){ response_[3]=2; return true; } }
			if(!history_){ response_[3]=3; return true; }
			if(!readAllowed){ response_[3]=4; return true; }
			history_(response_); return true;
		}
		if(p[1]==19){
			// 診断専用。物理操作の既定値を返し、ポリシーを書き換えない。
			for(std::size_t i=5;i<p.size();++i){ if(p[i]){ response_[3]=2; return true; } }
			if(p[4]>1){ response_[3]=2; return true; }
			const auto& spec=p[4]?approval_:entry_;
			if(!spec.keys){ response_[3]=3; return true; }
			keycore::imageWrite32(response_.data()+4,spec.keys); keycore::write16(response_.data()+8,static_cast<std::uint16_t>(spec.holdMs)); keycore::write16(response_.data()+10,static_cast<std::uint16_t>(spec.chordMs)); response_[12]=static_cast<std::uint8_t>(spec.kind); response_[13]=p[4]; response_[14]=p[4]?source_:0; response_[15]=p[4]?style_:0; return true;
		}
		if(p[1]==18){
			for(std::size_t i=4;i<p.size();++i){ if(p[i]){ response_[3]=2; return true; } }
			// ホストから許可は発行できない。明示ロックは既存権限の縮小だけを行う。
			normal_.reset(); flow_.cancel(e); locked_=true; return true;
		}
		if(p[1]==17){
			for(std::size_t i=4;i<p.size();++i){ if(p[i]){ response_[3]=2; return true; } }
			response_[4]=e.context.eligible; response_[5]=flow_.waiting(); response_[6]=flow_.sessionAllowed(e); response_[7]=wire(result());
			keycore::imageWrite32(response_.data()+8,flow_.remaining(e)); return true;
		}
		if(p[1]!=9 && p[1]!=10){
			// Restrictedでは診断情報だけを返し、設定内容はBasic選択後に公開する。
			if((p[1]==2 || p[1]==11 || p[1]==12) && !readAllowed){ response_[3]=4; return true; }
			if(flow_.state()==State::Pending && p[1]!=1 && p[1]!=2 && p[1]!=4){ response_[3]=5; return true; }
			if(!normal_.set(data,size,e.context.usb,e.now,allowed,idle) || normal_.get(response_.data(),response_.size())!=response_.size()){ reset(); return false; }
			return true;
		}
		const auto token=keycore::imageRead32(p.data()+8);
		const auto flags=keycore::imageRead32(p.data()+12);
		// 新規予約専用要求は旧受付番号への応答や保存の再開を許さない。
		if(!board_ || keycore::imageRead32(p.data()+4)!=board_ || !token || flags>(p[1]==9?1u:0u) || (flags && token<=receipt_)){ response_[3]=2; return true; }
		if(p[1]==9 && token!=receipt_){
			if(token<receipt_){ response_[3]=2; return true; }
			if(flow_.state()==State::Pending || e.transactionActive){ response_[3]=5; return true; }
			auto value=State::Denied;
			if(flow_.state()==State::CommitUncertain){ value=State::CommitUncertain; }
			else if(saveAllowed){ if(idle){ value=flow_.requestSave(e); }else{ value=State::Busy; } }
			receipt_=token; receiptState_=value; tracked_=value==State::Pending; response_[12]=wire(value);
		}else{
			if(token!=receipt_){ response_[3]=8; return true; }
			response_[12]=wire(result());
		}
		keycore::imageWrite32(response_.data()+4,board_); keycore::imageWrite32(response_.data()+8,token); return true;
	}
	std::size_t get(std::uint8_t interfaceNumber,std::uint8_t* data,std::size_t size,std::uint32_t session,bool readAllowed){
		if(!pending_ || session!=session_ || !data || size<response_.size()){ return 0; }
		if((response_[1]==2 || response_[1]==11 || response_[1]==12 || response_[1]==20 || response_[1]==21 || response_[1]==22) && !readAllowed){ std::fill(response_.begin()+4,response_.end(),0); response_[3]=4; }
		if(!response_[3] && response_[12]==1 && (response_[1]==9 || response_[1]==10) && receipt_ && keycore::imageRead32(response_.data()+8)==receipt_){ response_[12]=wire(result()); }
		std::copy(response_.begin(),response_.end(),data); pending_=false;
		gate_.response(interfaceNumber,data,response_.size(),session,pendingReceipt(session)); return response_.size();
	}
	bool take(std::uint32_t session,std::uint32_t token,bool ready){ return gate_.take(session,token,ready && token==pendingReceipt(session)); }
};
}
