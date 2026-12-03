#pragma once
#include <deferred_save.hpp>
#include <transaction_feature.hpp>
namespace keycore {
// 設定HID v1の任意拡張。実Flashの排他とUSB転送完了はボード側が保証する。
template<std::size_t Actions,class Store,class Save=DeferredSave<Actions,Store>> class SaveFeature {
	KeymapTransaction<Actions>& tx_;
	TransactionFeature<Actions> feature_;
	Save& save_;
	const std::uint32_t board_;
	ConfigPacket response_{};
	std::uint32_t session_=0, receipt_=0;
	bool observed_=false, pending_=false;
	void sync(std::uint32_t session){ if(!observed_ || session!=session_){ reset(); observed_=true; session_=session; } }
	static std::uint8_t wire(SaveState state){
		switch(state){
		case SaveState::Idle: return 0;
		case SaveState::Pending: return 1;
		case SaveState::Saved: return 2;
		case SaveState::Unchanged: return 3;
		case SaveState::Denied: return 4;
		case SaveState::Busy: return 5;
		case SaveState::Expired: return 6;
		case SaveState::Conflict: return 7;
		case SaveState::Invalid: return 8;
		case SaveState::StorageError: return 9;
		case SaveState::CommitUncertain: return 10;
		} return 9;
	}
public:
	SaveFeature(Configuration& config,KeymapTransaction<Actions>& tx,Save& save,std::uint32_t board):tx_(tx),feature_(config,tx),save_(save),board_(board){}
	SaveFeature(const SaveFeature&)=delete;
	SaveFeature& operator=(const SaveFeature&)=delete;
	void reset(){ feature_.reset(); save_.reset(); receipt_=0; pending_=false; observed_=false; response_={}; }
	// 未返却の応答がなく、現在の接続に属する保存予約だけをボードへ通知する。
	std::uint32_t pendingReceipt(std::uint32_t session) const{ if(!observed_ || session!=session_ || pending_ || !save_.pending()){ return 0; } return receipt_; }
	void tick(std::uint32_t session,std::uint32_t now,bool allowed,bool idle,bool execute){
		sync(session); feature_.tick(session,now,allowed,idle);
		save_.step(session,now,allowed,idle,tx_.active(),execute && !pending_);
	}
	// 分割保存は外側タスクからだけ、応答完了済みの予約と最新ガードを指定して進める。
	template<class Guard> void tickChecked(std::uint32_t session,std::uint32_t now,bool allowed,bool idle,Guard guard){
		sync(session); feature_.tick(session,now,allowed,idle);
		if(!pending_){ save_.stepChecked(session,now,allowed,idle,tx_.active(),guard); }
		else{ save_.step(session,now,allowed,idle,tx_.active(),false); }
	}
	bool set(const std::uint8_t* data,std::size_t size,std::uint32_t session,std::uint32_t now,bool allowed,bool idle){
		sync(session);
		if(!data || size!=response_.size() || pending_){ feature_.reset(); if(save_.pending()){ save_.reset(); } pending_=false; response_={}; return false; }
		ConfigPacket p{}; std::copy_n(data,size,p.begin());
		// 要求受信時にも許可・期限・競合を確認するが、書き込みは行わない。
		tick(session,now,allowed,idle,false); response_={}; pending_=true; response_[0]=1; response_[1]=p[1]; response_[2]=p[2];
		if(p[0]!=1){ response_[3]=1; return true; }
		if(p[3]){ response_[3]=2; return true; }
		if(p[1]<9){
			if(save_.pending() && (p[1]==3 || p[1]>=5)){ response_[3]=5; return true; }
			if(!feature_.set(data,size,session,now,allowed,idle) || feature_.get(response_.data(),response_.size())!=response_.size()){ reset(); return false; }
			return true;
		}
		if(p[1]!=9 && p[1]!=10){ response_[3]=3; return true; }
		const auto token=imageRead32(p.data()+8);
		const auto flags=imageRead32(p.data()+12);
		// 新規予約専用要求は旧受付番号への応答や保存の再開を許さない。
		if(!board_ || imageRead32(p.data()+4)!=board_ || !token || flags>(p[1]==9?1u:0u) || (flags && token<=receipt_)){ response_[3]=2; return true; }
		if(p[1]==9 && token!=receipt_){
			if(token<receipt_){ response_[3]=2; return true; }
			if(save_.pending() || tx_.active()){ response_[3]=5; return true; }
			const auto result=save_.request(session,now,allowed,idle,false);
			receipt_=token;
			response_[12]=wire(result);
		}else{
			if(token!=receipt_){ response_[3]=8; return true; }
			response_[12]=wire(save_.state());
		}
		imageWrite32(response_.data()+4,board_); imageWrite32(response_.data()+8,token); return true;
	}
	std::size_t get(std::uint8_t* data,std::size_t size,std::uint32_t session){
		sync(session); if(!pending_ || !data || size<response_.size()){ return 0; }
		std::copy(response_.begin(),response_.end(),data); pending_=false; return response_.size();
	}
};
}
