#pragma once
#include <keymap_store.hpp>
namespace keycore {
enum class SaveState:std::uint8_t { Idle, Pending, Saved, Unchanged, Denied, Busy, Expired, Conflict, Invalid, StorageError, CommitUncertain };
// USBコールバックでは保存を予約し、単一の安全な実行文脈からだけ実際に保存する。
template<std::size_t Actions,class Store> class DeferredSave {
	static_assert(Actions>0,"invalid keymap geometry");
protected:
	DynamicKeymap& map_;
	Store& store_;
private:
	const std::uint32_t board_;
	std::uint32_t timeout_;
	std::array<std::uint8_t,16+4*Actions> snapshot_{};
	std::uint32_t session_=0, started_=0;
	SaveState state_=SaveState::Idle;
	bool unchanged() const{
		if(keymapImageSize(map_)!=snapshot_.size() || map_.layers()!=snapshot_[5] || map_.keys()!=read16(snapshot_.data()+6)){ return false; }
		for(std::size_t l=0;l<map_.layers();++l){ for(std::size_t k=0;k<map_.keys();++k){ Action a{}; std::uint8_t bytes[4]; if(!map_.get(l,k,a) || !map_.validAction(a)){ return false; } encodeAction(bytes,a); if(!std::equal(bytes,bytes+4,snapshot_.data()+12+4*(l*map_.keys()+k))){ return false; } } }
		return true;
	}
protected:
	SaveState finish(SaveState result){ state_=result; return result; }
public:
	DeferredSave(DynamicKeymap& map,Store& store,std::uint32_t board,std::uint32_t timeout):map_(map),store_(store),board_(board),timeout_(timeout){}
	DeferredSave(const DeferredSave&)=delete;
	DeferredSave& operator=(const DeferredSave&)=delete;
	SaveState state() const{ return state_; }
	bool pending() const{ return state_==SaveState::Pending; }
	bool configureTimeout(std::uint32_t timeout){ if(pending() || !timeout || timeout>=0x80000000u){ return false; } timeout_=timeout; return true; }
	void reset(){ state_=SaveState::Idle; }
	SaveState request(std::uint32_t session,std::uint32_t now,bool allowed,bool idle,bool transactionActive){
		if(pending()){ return SaveState::Busy; }
		if(!allowed){ return finish(SaveState::Denied); }
		if(!idle || transactionActive){ return finish(SaveState::Busy); }
		if(!board_ || !timeout_ || timeout_>=0x80000000u || !saveKeymap(map_,board_,snapshot_.data(),snapshot_.size())){ return finish(SaveState::Invalid); }
		session_=session; started_=now; return finish(SaveState::Pending);
	}
	// 保存実行中も予約時の条件を副作用なく再検査できるようにする。
	SaveState validate(std::uint32_t session,std::uint32_t now,bool allowed,bool idle,bool transactionActive) const{
		if(!pending()){ return state_; }
		if(!allowed || session!=session_){ return SaveState::Denied; }
		if(now-started_>=timeout_){ return SaveState::Expired; }
		if(!idle || transactionActive){ return SaveState::Busy; }
		if(!unchanged()){ return SaveState::Conflict; }
		return SaveState::Pending;
	}
	// 実行許可はボードが判定し、未応答のUSB転送やFlash排他待ちではfalseにする。
	SaveState step(std::uint32_t session,std::uint32_t now,bool allowed,bool idle,bool transactionActive,bool execute){
		if(!pending()){ return state_; }
		const auto validation=validate(session,now,allowed,idle,transactionActive);
		if(validation!=SaveState::Pending){ return finish(validation); }
		if(!execute){ return state_; }
		switch(store_.save(map_,true,true)){
		case StoreResult::Ok: return finish(SaveState::Saved);
		case StoreResult::Unchanged: return finish(SaveState::Unchanged);
		case StoreResult::Denied: return finish(SaveState::Denied);
		case StoreResult::Busy: return finish(SaveState::Busy);
		case StoreResult::Invalid: return finish(SaveState::Invalid);
		case StoreResult::StorageError: return finish(SaveState::StorageError);
		}
		return finish(SaveState::StorageError);
	}
};
}
