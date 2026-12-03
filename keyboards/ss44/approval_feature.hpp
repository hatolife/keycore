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
	bool (*const historyReserve_)(const std::uint8_t*,std::size_t,std::uint32_t);
	std::array<std::uint8_t,48> historyCommand_{};
	std::size_t historyReceived_=0;
	std::uint32_t historyMode_=0,historySince_=0;
	bool historyReceiving_=false;
	keycore::ConfigPacket response_{};
	std::uint32_t receipt_=0,session_=0;
	bool pending_=false,tracked_=false,locked_=false;
	State receiptState_=State::Idle;
	std::uint32_t operationReceipt_=0;
	std::uint8_t operationState_=0;
	keycore::ConfigPacket operationRequest_{};
	std::array<std::uint8_t,4> operationBaseline_{};
	State result() const{ if(tracked_ || flow_.state()==State::CommitUncertain){ return flow_.state(); } return receiptState_; }
	void denyOperation(){
		if(operationState_==1){ operationState_=4; }
		flow_.cancelOperation(); normal_.reset(); operationRequest_={}; operationBaseline_={};
	}
	void syncOperation(const Evidence& e){
		if(operationState_==1 && (!flow_.operationStatus(e,operationReceipt_) || (operationRequest_[1]!=3 && !normal_.active()))){ denyOperation(); }
	}
	void clearHistoryCommand(){ historyCommand_.fill(0); historyReceived_=0; historyReceiving_=false; historyMode_=historySince_=0; }
	void expireHistory(const Evidence& e,bool allowed,bool idle){ if(historyReceiving_ && (!e.context.eligible || !allowed || !idle || e.transactionActive || e.context.mode!=historyMode_ || e.now-historySince_>=30000u)){ clearHistoryCommand(); } }
	bool historySet(const keycore::ConfigPacket& p,const Evidence& e,bool allowed,bool idle){
		if(!historyReserve_){ response_[3]=3; return true; }
		if(!allowed || !idle || e.transactionActive || operationState_==1 || flow_.state()==State::Pending){ clearHistoryCommand(); response_[3]=4; return true; }
		if(p[1]==27 || p[1]==29){
			clearHistoryCommand();
			for(std::size_t i=4;i<p.size();++i){ if(p[i]){ response_[3]=2; return true; } }
			historyReceiving_=p[1]==27; if(historyReceiving_){ historyMode_=e.context.mode; historySince_=e.now; } return true;
		}
		if(!historyReceiving_ || historyReceived_>=historyCommand_.size() || keycore::imageRead32(p.data()+4)!=historyReceived_){ clearHistoryCommand(); response_[3]=2; return true; }
		std::copy_n(p.data()+8,8,historyCommand_.data()+historyReceived_); historyReceived_+=8; return true;
	}
	void operationReply(std::uint8_t state){
		keycore::imageWrite32(response_.data()+4,board_); keycore::imageWrite32(response_.data()+8,operationReceipt_); response_[12]=state;
	}
	// op23で候補を固定、op24で照会、op25で単回適用、op26で取消。旧書込みopは操作単位構成で拒否する。
	bool operationSet(const keycore::ConfigPacket& p,const Evidence& e,bool allowed,bool idle,bool operationAllowed){
		if(style_!=2){ response_[3]=3; return true; }
		if(p[1]==23){
			if(operationState_==1 || flow_.state()==State::Pending){ response_[3]=5; return true; }
			if(!allowed || !operationAllowed){ response_[3]=4; return true; }
			if(!idle){ response_[3]=5; return true; }
			keycore::ConfigPacket candidate{}; candidate[0]=1; candidate[1]=p[4];
			std::array<std::uint8_t,4> baseline{};
			for(std::size_t i=12;i<p.size();++i){ if(p[i]){ response_[3]=2; return true; } }
			if(candidate[1]==3){
				candidate[4]=p[6]; candidate[5]=p[7]; candidate[6]=p[5]; std::copy_n(p.data()+8,4,candidate.data()+8);
				if(!normal_.prepareSet(candidate,baseline)){ response_[3]=2; return true; }
			}else if(candidate[1]==7 || candidate[1]==15 || (historyReserve_ && candidate[1]==32)){
				for(std::size_t i=5;i<12;++i){ if(p[i]){ response_[3]=2; return true; } }
				if(!normal_.prepareCommit(candidate[1])){ response_[3]=7; return true; }
			}else{ response_[3]=2; return true; }
			const auto id=flow_.requestOperation(e);
			if(!id){ response_[3]=4; return true; }
			operationReceipt_=id; operationRequest_=candidate; operationBaseline_=baseline; operationState_=1; operationReply(1); return true;
		}
		if(!board_ || keycore::imageRead32(p.data()+4)!=board_ || keycore::imageRead32(p.data()+8)!=operationReceipt_ || !operationReceipt_ || keycore::imageRead32(p.data()+12)){ response_[3]=2; return true; }
		if(p[1]==24){
			const auto state=operationState_==1?flow_.operationStatus(e,operationReceipt_):operationState_;
			if(!state){ denyOperation(); operationReply(4); }else{ operationReply(state); }
			return true;
		}
		if(operationState_!=1){ response_[3]=7; return true; }
		if(p[1]==26){ denyOperation(); operationReply(4); return true; }
		if(!operationAllowed || !idle || flow_.operationStatus(e,operationReceipt_)!=2){ denyOperation(); response_[3]=4; return true; }
		const auto candidate=operationRequest_;
		std::array<std::uint8_t,4> baseline{};
		const bool same=candidate[1]==3?(normal_.prepareSet(candidate,baseline) && baseline==operationBaseline_):normal_.verifyCommit(candidate[1]);
		// 照合失敗や誤った確定要求も予約を消費する。同じ承認で再試行しない。
		if(!same || !flow_.consumeOperation(e,operationReceipt_)){ denyOperation(); response_[3]=7; return true; }
		operationRequest_={}; operationBaseline_={}; operationState_=4;
		keycore::ConfigPacket result{};
		if(!normal_.set(candidate.data(),candidate.size(),e.context.usb,e.now,true,idle) || normal_.get(result.data(),result.size())!=result.size()){ normal_.reset(); return false; }
		if(result[3]){ normal_.reset(); response_[3]=result[3]; return true; }
		operationState_=3; operationReply(3); return true;
	}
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
	ApprovalFeature(Normal& normal,Flow& flow,Completion& completion,std::uint32_t board,keycore::ConfigGestureSpec entry={},keycore::ConfigGestureSpec approval={},void (*history)(keycore::ConfigPacket&)=nullptr,std::uint8_t (*historyEntry)(const keycore::ConfigPacket&,keycore::ConfigPacket&)=nullptr,std::uint8_t source=0,std::uint8_t style=0,bool (*historyReserve)(const std::uint8_t*,std::size_t,std::uint32_t)=nullptr):normal_(normal),flow_(flow),gate_(completion,board),board_(board),entry_(entry),source_(source),approval_(approval),style_(style),history_(history),historyEntry_(historyEntry),historyReserve_(historyReserve){}
	// 保護設定の適用後に診断情報も更新する。HID要求からは呼ばない。
	void configureApproval(keycore::ConfigGestureSpec spec,std::uint8_t style=0){ reset(); approval_=spec; style_=style; }
	void reset(){ denyOperation(); normal_.reset(); if(tracked_){ receiptState_=flow_.state(); if(receiptState_==State::Pending){ receiptState_=State::Denied; } tracked_=false; } flow_.reset(); clearHistoryCommand(); if(historyReserve_){ historyReserve_(nullptr,0,session_); } gate_.reset(); pending_=locked_=false; response_={}; }
	// 保留中はRAM候補だけを保持する。物理ジェスチャー中の入力停止不足で候補を破棄しない。
	void tick(const Evidence& e,bool allowed,bool idle){
		expireHistory(e,allowed,idle);
		if(style_!=2){ normal_.tick(e.context.usb,e.now,allowed,idle); return; }
		syncOperation(e);
		normal_.tick(e.context.usb,e.now,flow_.sessionAllowed(e),operationState_==1 || idle);
		syncOperation(e);
	}
	bool takeLock(){ const bool value=locked_; locked_=false; return value; }
	std::uint32_t pendingReceipt(std::uint32_t session) const{ if(!pending_ && session && session==session_ && tracked_ && flow_.state()==State::Pending){ return receipt_; } return 0; }
	bool set(const std::uint8_t* data,std::size_t size,const Evidence& e,bool allowed,bool idle,bool saveAllowed,bool readAllowed,bool operationAllowed=false){
		gate_.reset();
		if(!data || size!=response_.size() || pending_){ reset(); return false; }
		// 実接続の世代失効はボード側が処理済み。初回要求で成立済み物理承認を消さない。
		if(session_!=e.context.usb){ clearHistoryCommand(); if(historyReserve_){ historyReserve_(nullptr,0,session_); } denyOperation(); operationReceipt_=0; operationState_=0; receipt_=0; receiptState_=State::Idle; tracked_=false; session_=e.context.usb; }
		syncOperation(e); expireHistory(e,allowed,idle);
		keycore::ConfigPacket p{}; std::copy_n(data,size,p.begin());
		response_={}; pending_=true; response_[0]=1; response_[1]=p[1]; response_[2]=p[2];
		if(p[0]!=1){ clearHistoryCommand(); response_[3]=1; return true; }
		if(p[3]){ clearHistoryCommand(); response_[3]=2; return true; }
		if(p[1]>=27 && p[1]<=29){ return historySet(p,e,allowed,idle); }
		if(historyReceiving_ && p[1]!=9){ clearHistoryCommand(); }
		if(p[1]>=23 && p[1]<=26){ return operationSet(p,e,allowed,idle,operationAllowed); }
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
			denyOperation(); normal_.reset(); flow_.cancel(e); locked_=true; return true;
		}
		if(p[1]==17){
			for(std::size_t i=4;i<p.size();++i){ if(p[i]){ response_[3]=2; return true; } }
			response_[4]=e.context.eligible; response_[5]=flow_.waiting(); response_[6]=flow_.sessionAllowed(e); response_[7]=wire(result());
			keycore::imageWrite32(response_.data()+8,flow_.remaining(e)); return true;
		}
		if(operationState_==1 && p[1]!=10){ response_[3]=5; return true; }
		if(style_==2 && (p[1]==3 || p[1]==7 || p[1]==15 || (historyReserve_ && p[1]==32))){ response_[3]=4; return true; }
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
		if(!board_ || keycore::imageRead32(p.data()+4)!=board_ || !token || flags>(p[1]==9?(historyReserve_?2u:1u):0u) || (flags && token<=receipt_)){ clearHistoryCommand(); response_[3]=2; return true; }
		if(p[1]==9 && token!=receipt_){
			if(token<receipt_){ response_[3]=2; return true; }
			if(flow_.state()==State::Pending || e.transactionActive){ clearHistoryCommand(); response_[3]=5; return true; }
			auto value=State::Denied;
			if(flow_.state()==State::CommitUncertain){ value=State::CommitUncertain; }
			else if(saveAllowed){
				if(idle){
					bool bound=true;
					if(flags==2){ bound=historyReserve_ && historyReceiving_ && historyReceived_==historyCommand_.size() && historyReserve_(historyCommand_.data(),historyCommand_.size(),e.context.usb); }
					else if(historyReserve_){ bound=historyReserve_(nullptr,0,e.context.usb); }
					if(bound){ value=flow_.requestSave(e); }else{ value=State::Invalid; }
				}else{ value=State::Busy; }
			}
			clearHistoryCommand();
			if(value!=State::Pending && historyReserve_){ historyReserve_(nullptr,0,e.context.usb); }
			receipt_=token; receiptState_=value; tracked_=value==State::Pending; response_[12]=wire(value);
		}else{
			clearHistoryCommand();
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
