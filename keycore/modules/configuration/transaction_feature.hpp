#pragma once
#include <keymap_transaction.hpp>
namespace keycore {
// 設定専用HID v1の拡張。認証HIDやFlashには接続しない。
template<std::size_t Actions> class TransactionFeature {
	Configuration& config_;
	KeymapTransaction<Actions>& tx_;
	ConfigPacket response_{};
	bool pending_=false;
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
	static bool zeros(const ConfigPacket& p,std::size_t start){ for(std::size_t i=start;i<p.size();++i){ if(p[i]){ return false; } } return true; }
public:
	TransactionFeature(Configuration& config,KeymapTransaction<Actions>& tx):config_(config),tx_(tx){}
	bool active() const{ return tx_.active(); }
	bool prepareSet(const ConfigPacket& p,std::array<std::uint8_t,4>& baseline) const{ return !active() && config_.prepareSet(p,baseline); }
	bool prepareCommit(std::uint8_t op) const{ return op==7 && tx_.readyToCommit(); }
	bool verifyCommit(std::uint8_t op) const{ return prepareCommit(op); }
	void reset(){ tx_.abort(); pending_=false; response_={}; }
	void tick(std::uint32_t session,std::uint32_t now,bool allowed,bool idle){ if(tx_.active()){ tx_.tick(session,now,allowed,idle); } }
	bool set(const std::uint8_t* data,std::size_t size,std::uint32_t session,std::uint32_t now,bool allowed,bool idle){
		if(!data || size!=response_.size()){ reset(); return false; }
		ConfigPacket p{}; std::copy_n(data,size,p.begin());
		const bool outstanding=pending_; pending_=true; response_={}; response_[0]=1; response_[1]=p[1]; response_[2]=p[2];
		auto fail=[&](std::uint8_t code){ tx_.abort(); response_[3]=code; return true; };
		if(p[0]!=1){ return fail(1); }
		if(p[3]){ return fail(2); }
		if(outstanding && (tx_.active() || p[1]>=5)){ return fail(5); }
		if(p[1]<5){
			tick(session,now,allowed,idle);
			if(p[1]==3 && tx_.active()){ response_[3]=5; return true; }
			response_=config_.process(p,allowed,idle); return true;
		}
		TransactionResult result=TransactionResult::Invalid;
		switch(p[1]){
		case 5:
			if(!zeros(p,12)){ return fail(2); }
			result=tx_.begin(imageRead32(p.data()+4),imageRead32(p.data()+8),session,now,allowed,idle); break;
		case 6:{
			const auto offset=imageRead32(p.data()+4);
			if(offset>=tx_.imageSize()){ return fail(2); }
			const auto n=std::min<std::size_t>(8,tx_.imageSize()-offset);
			if(!zeros(p,8+n)){ return fail(2); }
			result=tx_.append(offset,p.data()+8,n,session,now,allowed,idle); break;
		}
		case 7:
			if(!zeros(p,4)){ return fail(2); }
			result=tx_.commit(session,now,allowed,idle); break;
		case 8:
			if(!zeros(p,4)){ return fail(2); }
			tx_.abort(); result=TransactionResult::Ok; break;
		default: return fail(3);
		}
		response_[3]=status(result); return true;
	}
	std::size_t get(std::uint8_t* data,std::size_t size){
		if(!pending_ || !data || size<response_.size()){ return 0; }
		std::copy(response_.begin(),response_.end(),data); pending_=false; return response_.size();
	}
};
}
