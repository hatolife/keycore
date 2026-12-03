#pragma once
#include <history_configuration_transaction.hpp>
namespace keycore {
// 既存KCKM/KCTD設定HIDに一体RAM転送を追加し、全設定操作を排他する。Flash操作は行わない。
template<class Normal,class Runtime> class HistoryConfigurationFeature {
	Normal& normal_;
	HistoryConfigurationTransaction<Runtime> tx_;
	typename Runtime::Legacy& scratch_;
	ConfigPacket response_{};
	std::uint32_t session_=0;
	bool observed_=false,pending_=false;
	void sync(std::uint32_t session){ if(!observed_ || session!=session_){ reset(); session_=session; observed_=true; } }
	static bool zeros(const ConfigPacket& p,std::size_t start){ for(std::size_t i=start;i<p.size();++i){ if(p[i]){ return false; } } return true; }
	static std::uint8_t status(TransactionResult r){
		switch(r){
		case TransactionResult::Ok: return 0;
		case TransactionResult::Invalid: return 2;
		case TransactionResult::Denied: return 4;
		case TransactionResult::Busy: return 5;
		case TransactionResult::Expired: return 6;
		case TransactionResult::Conflict: return 7;
		case TransactionResult::Inactive: return 8;
		} return 2;
	}
public:
	HistoryConfigurationFeature(Normal& normal,Runtime& runtime,typename Runtime::Legacy& scratch,std::uint32_t board,std::uint32_t timeout):normal_(normal),tx_(runtime,board,timeout),scratch_(scratch){}
	bool active() const{ return normal_.active() || tx_.active(); }
	bool prepareSet(const ConfigPacket& p,std::array<std::uint8_t,4>& baseline) const{ return !tx_.active() && normal_.prepareSet(p,baseline); }
	bool prepareCommit(std::uint8_t op){ if(op==32){ return !normal_.active() && tx_.readyToCommit(); } return !tx_.active() && normal_.prepareCommit(op); }
	bool verifyCommit(std::uint8_t op) const{ if(op==32){ return !normal_.active() && tx_.readyToCommit(); } return !tx_.active() && normal_.verifyCommit(op); }
	void reset(){ normal_.reset(); tx_.abort(); response_={}; observed_=pending_=false; }
	void tick(std::uint32_t session,std::uint32_t now,bool allowed,bool idle){ sync(session); normal_.tick(session,now,allowed,idle); if(tx_.active()){ tx_.tick(session,now,allowed,idle); } }
	bool set(const std::uint8_t* data,std::size_t size,std::uint32_t session,std::uint32_t now,bool allowed,bool idle){
		sync(session);
		if(!data || size!=response_.size() || pending_){ reset(); return false; }
		ConfigPacket p{}; std::copy_n(data,size,p.begin()); pending_=true; response_={}; response_[0]=1; response_[1]=p[1]; response_[2]=p[2];
		auto fail=[&](std::uint8_t code){ normal_.reset(); tx_.abort(); response_[3]=code; return true; };
		if(p[0]!=1){ return fail(1); }
		if(p[3]){ return fail(2); }
		if(p[1]<30 || p[1]>33){
			if(tx_.active()){ response_[3]=5; return true; }
			if(!normal_.set(data,size,session,now,allowed,idle) || normal_.get(response_.data(),response_.size())!=response_.size()){ reset(); return false; }
			return true;
		}
		if(normal_.active()){ response_[3]=5; return true; }
		TransactionResult result=TransactionResult::Invalid;
		switch(p[1]){
		case 30:
			if(!zeros(p,12)){ return fail(2); }
			result=tx_.begin(imageRead32(p.data()+4),imageRead32(p.data()+8),session,now,allowed,idle,scratch_); break;
		case 31:{
			const auto offset=imageRead32(p.data()+4);
			if(offset>=tx_.imageSize()){ return fail(2); }
			const auto n=std::min<std::size_t>(8,tx_.imageSize()-offset);
			if(!zeros(p,8+n)){ return fail(2); }
			result=tx_.append(offset,p.data()+8,n,session,now,allowed,idle); break;
		}
		case 32:
			if(!zeros(p,4)){ return fail(2); }
			result=tx_.commit(session,now,allowed,idle); break;
		case 33:
			if(!zeros(p,4)){ return fail(2); }
			tx_.abort(); result=TransactionResult::Ok; break;
		}
		response_[3]=status(result); return true;
	}
	std::size_t get(std::uint8_t* data,std::size_t size){
		if(!pending_ || !data || size<response_.size()){ return 0; }
		std::copy(response_.begin(),response_.end(),data); pending_=false; return response_.size();
	}
};
}
