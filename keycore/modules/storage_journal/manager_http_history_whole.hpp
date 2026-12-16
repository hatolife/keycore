#pragma once
#include <manager_http_history_restore.hpp>
namespace keycore {
// 20,272Bの認証暗号を格納できる明示構成だけで使用する。通常版・単一世代版に作業領域を増やさない。
// POSTの上限を広げず、KRT全体を8KiB・8KiB・残りの順で受信。復号は完全受信後の1回のみ。
template<class Store,class Port> class ManagerHttpWholeHistoryRestore:public ManagerHttpHistoryRestore<Store,Port> {
	using Base=ManagerHttpHistoryRestore<Store,Port>;
	using S=ManagerHttpStatus;
	using R=typename Store::Result;
	using I=HistoryImportStatus;
	static constexpr std::size_t Total=ManagerHistoryFrameSizes::EncryptedWhole;
	static constexpr std::size_t Chunk=8192;
	std::array<std::uint8_t,Total> cipher_{};
	std::size_t offset_=0;
	std::uint64_t responseConnection_=0;
	ManagerHistoryRestoreContext scope_{};
	std::uint32_t received_=0;
	void discard(){
		volatile auto* p=cipher_.data(); for(std::size_t i=0;i<offset_;++i){ p[i]=0; }
		offset_=0; responseConnection_=0; scope_={}; received_=0;
	}
	bool active(const ManagerHttpPeer& p,std::uint32_t now){
		return offset_ && now-received_<30000u && this->allowed(p,now) && scope_.channel==p.channel &&
			scope_.generation==p.generation && this->owner_.sessionId(p.channel,now)==scope_.session &&
			this->port_.restoreAllowed(scope_) && !this->restore_.pending();
	}
	S finish(const ManagerHttpPeer& p,std::uint8_t* out,std::size_t cap,std::size_t& n){
		this->clear(); this->peer_=p; this->context_=scope_; this->started_=received_;
		typename Base::Restore::Preview view{}; std::uint64_t id=0; I status=I::Invalid; bool visited=false,duplicate=false;
		auto clock=[&](){ return this->port_.clock(); };
		auto permit=[&](){ return this->allowed(p,clock()) && this->owner_.sessionId(p.channel,clock())==scope_.session &&
			clock()-received_<30000u && this->port_.restoreAllowed(scope_); };
		const bool decoded=this->port_.decryptWhole(scope_,cipher_.data(),cipher_.size(),[&](const auto& image){
			if(visited){ duplicate=true; return false; } visited=true;
			if(!permit()){ return false; }
			status=this->restore_.prepareWhole(p,scope_.revision,image,view,id,clock,permit); return status==I::Ready;
		});
		const bool ok=decoded && visited && !duplicate && status==I::Ready && id && permit() && this->preview(view,id,out,cap,n);
		discard(); if(!ok){ this->clear(); return S::Denied; }
		// KCRP v2は全置換専用。旧版クライアントに単一追加として受理させない。
		out[4]=2; this->target_=id; this->result_=R::Pending; this->reply(p,Base::Reply::Prepare); return S::Ok;
	}
public:
	using Base::Base;
	~ManagerHttpWholeHistoryRestore(){ discard(); }
	static bool matches(const ManagerHttpRequest& r){ return Base::matches(r) || (r.post && r.path.equals("/api/v1/history-restore-whole")); }
	void poll(std::uint32_t now){
		Base::poll(now);
		if(offset_ && (now-received_>=30000u || !this->port_.restoreAllowed(scope_) ||
			this->owner_.sessionId(scope_.channel,now)!=scope_.session || this->access_.generation()!=scope_.generation)){ discard(); }
	}
	S dispatch(const ManagerHttpRequest& r,const ManagerHttpPeer& p,std::uint32_t,std::uint8_t* out,std::size_t cap,std::size_t& n){
		n=0; const auto now=this->port_.clock(); poll(now);
		if(!matches(r)){ return S::NotFound; }
		if(!this->allowed(p,now)){ return S::Denied; }
		if(responseConnection_ || this->response_.connection){ return S::Busy; }
		if(!r.path.equals("/api/v1/history-restore-whole")){ return offset_?S::Busy:Base::dispatch(r,p,now,out,cap,n); }
		if(this->restore_.pending()){ return S::Busy; }
		if(offset_ && !active(p,now)){ return S::Denied; }
		const std::size_t amount=Total-offset_>Chunk?Chunk:Total-offset_;
		if(!r.body.data || r.body.size!=amount+8 || !out || cap<832 || this->read(r.body.data+4,4)!=offset_){ discard(); return S::Invalid; }
		const auto revision=static_cast<std::uint32_t>(this->read(r.body.data,4));
		if(!offset_){
			const ManagerHistoryRestoreContext ctx{this->restore_.deviceId(),p.channel,p.generation,this->owner_.sessionId(p.channel,now),revision,0,true};
			if(!ctx.valid() || static_cast<unsigned char>(r.body.data[8])!=0x80 || !this->port_.restoreAllowed(ctx)){ return S::Denied; }
			scope_=ctx; received_=now;
		}
		if(scope_.revision!=revision){ discard(); return S::Invalid; }
		std::copy_n(reinterpret_cast<const std::uint8_t*>(r.body.data+8),amount,cipher_.data()+offset_); offset_+=amount;
		if(offset_==Total){ return finish(p,out,cap,n); }
		responseConnection_=p.connection; out[0]=static_cast<std::uint8_t>(offset_/Chunk); n=1; return S::Ok;
	}
	bool permit(const ManagerHttpPeer& p,std::uint32_t now){
		if(responseConnection_){ return p.connection==responseConnection_ && active(p,now); }
		return Base::permit(p,now);
	}
	void responseComplete(std::uint64_t connection,bool ok,std::uint32_t now){
		if(!responseConnection_){ Base::responseComplete(connection,ok,now); return; }
		if(connection!=responseConnection_){ return; }
		responseConnection_=0; if(!ok){ discard(); }else{ poll(now); }
	}
	void channelClosed(std::uint64_t channel){ if(channel && channel==scope_.channel){ discard(); } Base::channelClosed(channel); }
	ManagerHttpRoute route(){
		return {this,matches,
			[](void* q,const ManagerHttpRequest& r,const ManagerHttpPeer& p,std::uint32_t now,std::uint8_t* out,std::size_t cap,std::size_t& n){ return static_cast<ManagerHttpWholeHistoryRestore*>(q)->dispatch(r,p,now,out,cap,n); },
			[](void* q,const ManagerHttpPeer& p,std::uint32_t now){ return static_cast<ManagerHttpWholeHistoryRestore*>(q)->permit(p,now); },
			[](void* q,std::uint64_t id,bool ok,std::uint32_t now){ static_cast<ManagerHttpWholeHistoryRestore*>(q)->responseComplete(id,ok,now); },
			[](void* q,std::uint64_t channel){ static_cast<ManagerHttpWholeHistoryRestore*>(q)->channelClosed(channel); }};
	}
};
}
