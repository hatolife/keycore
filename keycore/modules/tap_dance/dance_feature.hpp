#pragma once
#include <dance_transaction.hpp>
#include <transaction_feature.hpp>
namespace keycore {
// 通常の設定HIDと排他的に使うKCTD RAM転送の試験拡張。Flashには接続しない。
template<std::size_t Actions,std::size_t Capacity,class Store> class DanceFeature {
	TransactionFeature<Actions> normal_;
	KeymapTransaction<Actions>& normalTx_;
	DanceTransaction<Capacity> danceTx_;
	const DynamicKeymap& map_;
	Store& store_;
	const std::uint32_t board_;
	std::array<std::uint8_t,16+DanceRecordSize*Capacity> snapshot_{};
	std::size_t snapshotSize_=0;
	ConfigPacket response_{};
	std::uint32_t session_=0;
	bool observed_=false, pending_=false;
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
	DanceFeature(Configuration& config,KeymapTransaction<Actions>& normalTx,const DynamicKeymap& map,Store& store,std::uint32_t board,std::uint32_t timeout):normal_(config,normalTx),normalTx_(normalTx),danceTx_(map,board,timeout),map_(map),store_(store),board_(board){}
	bool active() const{ return normalTx_.active() || danceTx_.active(); }
	bool prepareSet(const ConfigPacket& p,std::array<std::uint8_t,4>& baseline) const{ return !active() && normal_.prepareSet(p,baseline); }
	bool prepareCommit(std::uint8_t op){
		if(op==7){ return !danceTx_.active() && normal_.prepareCommit(op); }
		if(op!=15 || normalTx_.active() || !danceTx_.readyToCommit()){ return false; }
		snapshotSize_=danceImageSize(map_,store_.danceCount());
		if(!snapshotSize_ || snapshotSize_>snapshot_.size() || !store_.exportDanceImage(map_,snapshot_.data(),snapshotSize_)){ snapshotSize_=0; return false; }
		return true;
	}
	bool verifyCommit(std::uint8_t op) const{
		if(op==7){ return !danceTx_.active() && normal_.verifyCommit(op); }
		return op==15 && !normalTx_.active() && danceTx_.readyToCommit() && snapshotSize_ && store_.matchesDanceImage(map_,snapshot_.data(),snapshotSize_);
	}
	void reset(){ normal_.reset(); danceTx_.abort(); snapshotSize_=0; pending_=false; observed_=false; response_={}; }
	void tick(std::uint32_t session,std::uint32_t now,bool allowed,bool idle){ sync(session); normal_.tick(session,now,allowed,idle); if(danceTx_.active()){ danceTx_.tick(session,now,allowed,idle); } }
	bool set(const std::uint8_t* data,std::size_t size,std::uint32_t session,std::uint32_t now,bool allowed,bool idle){
		sync(session);
		if(!data || size!=response_.size() || pending_){ reset(); return false; }
		ConfigPacket p{}; std::copy_n(data,size,p.begin()); pending_=true; response_={}; response_[0]=1; response_[1]=p[1]; response_[2]=p[2];
		auto fail=[&](std::uint8_t code){ normal_.reset(); danceTx_.abort(); snapshotSize_=0; response_[3]=code; return true; };
		if(p[0]!=1){ return fail(1); }
		if(p[3]){ return fail(2); }
		if(p[1]<11){
			if(danceTx_.active()){ response_[3]=5; return true; }
			snapshotSize_=0;
			if(!normal_.set(data,size,session,now,allowed,idle) || normal_.get(response_.data(),response_.size())!=response_.size()){ reset(); return false; }
			return true;
		}
		if(normalTx_.active()){ response_[3]=5; return true; }
		if(p[1]==11 || p[1]==12){
			if(danceTx_.active()){ response_[3]=5; return true; }
			if(p[1]==11){
				if(!zeros(p,4)){ return fail(2); }
				snapshotSize_=danceImageSize(map_,store_.danceCount());
				if(!snapshotSize_ || snapshotSize_>snapshot_.size() || !store_.exportDanceImage(map_,snapshot_.data(),snapshotSize_)){ return fail(2); }
				imageWrite32(response_.data()+4,static_cast<std::uint32_t>(snapshotSize_)); imageWrite32(response_.data()+8,static_cast<std::uint32_t>(Capacity)); imageWrite32(response_.data()+12,board_); return true;
			}
			const auto offset=imageRead32(p.data()+4);
			if(!zeros(p,8) || offset%8 || offset>=snapshotSize_){ return fail(2); }
			imageWrite32(response_.data()+4,offset); std::copy_n(snapshot_.data()+offset,8,response_.data()+8); return true;
		}
		snapshotSize_=0;
		TransactionResult result=TransactionResult::Invalid;
		switch(p[1]){
		case 13:
			if(!zeros(p,12)){ return fail(2); }
			result=danceTx_.begin(imageRead32(p.data()+4),imageRead32(p.data()+8),session,now,allowed,idle); break;
		case 14:
			result=danceTx_.append(imageRead32(p.data()+4),p.data()+8,8,session,now,allowed,idle); break;
		case 15:
			if(!zeros(p,4)){ return fail(2); }
			result=danceTx_.commit(session,now,allowed,idle,[&](const std::uint8_t* in,std::size_t n){ return store_.applyDanceImage(map_,in,n,now,allowed,idle); }); break;
		case 16:
			if(!zeros(p,4)){ return fail(2); }
			danceTx_.abort(); result=TransactionResult::Ok; break;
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
