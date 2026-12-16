#pragma once
#include "manager_history_transfer.hpp"
#include <keycore/manager_http_router.hpp>
namespace keycore {
// 評価専用。製品に経路を自動登録しない。平文設定、保存庫鍵、OpenPGP鍵は扱わない。
// Port は操作別再認証済みの事前照合、または検証済み退避証明に対応する確定対象を返す。
// HTTP本文を根拠に対象・許可を作らない。クロック・CSPRNG・失効確認は本体からのみ供給する。
template<class Port> class ManagerHttpHistoryGrant {
	using Status=ManagerHttpStatus;
	using Purpose=HistoryTransferPurpose;
	ManagerHistoryTransfer& transfer_; Port& port_;
	ManagerHttpPeer response_{};
	std::uint64_t id_=0;
	Purpose purpose_=Purpose::Incoming;
	std::size_t size_=0;
	static std::uint32_t get(const char* p){
		std::uint32_t value=0;
		for(unsigned i=0;i<4;++i){ value|=std::uint32_t(static_cast<unsigned char>(p[i]))<<(8*i); }
		return value;
	}
	bool current(const ManagerHistoryRestoreContext& c){
		ManagerHistoryRestoreContext approved{};
		return port_.approved(response_,purpose_,size_,approved) && approved.valid() && approved==c;
	}
	void clear(){ response_={}; id_=0; size_=0; purpose_=Purpose::Incoming; }
public:
	ManagerHttpHistoryGrant(ManagerHistoryTransfer& transfer,Port& port):transfer_(transfer),port_(port){}
	ManagerHttpHistoryGrant(const ManagerHttpHistoryGrant&)=delete;
	ManagerHttpHistoryGrant& operator=(const ManagerHttpHistoryGrant&)=delete;
	~ManagerHttpHistoryGrant(){ if(id_){ transfer_.channelClosed(response_.channel); } }
	static bool matches(const ManagerHttpRequest& r){ return r.post && r.path.equals("/api/v1/history-restore-grant"); }
	Status dispatch(const ManagerHttpRequest& r,const ManagerHttpPeer& p,std::uint8_t* out,std::size_t capacity,std::size_t& written){
		written=0;
		if(!matches(r)){ return Status::NotFound; }
		if(id_){ return Status::Busy; }
		if(!p.usbManagement || p.transport!=ManagerTransport::VerifiedHttps || !p.connection || !p.channel || !p.generation){ return Status::Denied; }
		const auto* body=r.body.data;
		if(!out || capacity<ManagerHistoryTransfer::GrantBytes || !body || r.body.size!=16 ||
			body[0]<1 || body[0]>3 || (body[1]!=0 && body[1]!=1) || body[2] || body[3]){ return Status::Invalid; }
		const auto purpose=static_cast<Purpose>(body[0]); const auto length=get(body+12);
		ManagerHistoryRestoreContext c{};
		if(!port_.approved(p,purpose,length,c) || !c.valid() || c.whole!=(body[1]!=0) || c.revision!=get(body+4) ||
			c.destination!=get(body+8) || c.channel!=p.channel || c.generation!=p.generation){ return Status::Denied; }
		response_=p; purpose_=purpose; size_=length;
		SecretBuffer<ManagerHistoryTransfer::GrantBytes> grant;
		id_=transfer_.issue(p,c,purpose,length,[&](){ return port_.clock(); },
			[&](const ManagerHistoryRestoreContext& ctx){ return current(ctx); },
			[&](std::uint8_t* bytes,std::size_t n){ return port_.random(bytes,n); },
			[&](const ManagerHistoryTransfer::Header& h,const SecretBuffer<32>& key){
				std::copy(h.begin(),h.end(),grant.data()); std::copy_n(key.data(),key.size(),grant.data()+h.size()); return true;
			});
		if(!id_){ clear(); return Status::Denied; }
		std::copy_n(grant.data(),grant.size(),out); written=grant.size(); return Status::Ok;
	}
	bool permit(const ManagerHttpPeer& p){
		return id_ && transfer_.delivering(id_,p,port_.clock(),[&](const ManagerHistoryRestoreContext& c){ return current(c); });
	}
	void complete(std::uint64_t connection,bool delivered){
		if(!id_ || response_.connection!=connection){ return; }
		transfer_.delivered(id_,response_,delivered,[&](){ return port_.clock(); },
			[&](const ManagerHistoryRestoreContext& c){ return current(c); });
		clear();
	}
	void channelClosed(std::uint64_t channel){
		transfer_.channelClosed(channel);
		if(channel && response_.channel==channel){ clear(); }
	}
	ManagerHttpRoute route(){
		return {this,matches,
			[](void* x,const ManagerHttpRequest& r,const ManagerHttpPeer& p,std::uint32_t,std::uint8_t* out,std::size_t cap,std::size_t& n){ return static_cast<ManagerHttpHistoryGrant*>(x)->dispatch(r,p,out,cap,n); },
			[](void* x,const ManagerHttpPeer& p,std::uint32_t){ return static_cast<ManagerHttpHistoryGrant*>(x)->permit(p); },
			[](void* x,std::uint64_t connection,bool ok,std::uint32_t){ static_cast<ManagerHttpHistoryGrant*>(x)->complete(connection,ok); },
			[](void* x,std::uint64_t channel){ static_cast<ManagerHttpHistoryGrant*>(x)->channelClosed(channel); }};
	}
};
}
