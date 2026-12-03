#pragma once
#include <keycore/event.hpp>
namespace keycore {
// 検証済みの全キー状態を受け取り、通信断では押下状態を解放する。
class RemoteKeys {
	bool* state_;
	std::size_t count_, offset_;
	std::uint32_t last_=0;
	bool connected_=false;
	const bool cancelReleased_;
public:
	RemoteKeys(bool* state,std::size_t count,std::size_t offset,bool cancelReleased=false):state_(state),count_(count),offset_(offset),cancelReleased_(cancelReleased){}
	template<class Emit> bool snapshot(const bool* keys,std::size_t count,std::uint32_t now,Emit emit){
		if(!keys || count!=count_){ return false; }
		for(std::size_t i=0;i<count_;++i){ if(state_[i]!=keys[i]){ state_[i]=keys[i]; emit(Event{offset_+i,state_[i],now}); } }
		last_=now; connected_=true;
		return true;
	}
	template<class Emit> void tick(std::uint32_t now,std::uint32_t timeout,Emit emit){
		if(!connected_ || now-last_<timeout){ return; }
		connected_=false;
		for(std::size_t i=0;i<count_;++i){ if(state_[i] || cancelReleased_){ state_[i]=false; emit(Event{offset_+i,false,now,true}); } }
	}
};
}
