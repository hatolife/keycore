#pragma once
#include "keyboard.hpp"
#include "physical_presence_bridge.h"
#include <feature.hpp>

namespace sss44 {
// 左の物理位置R3C0。承認は印字や論理Usageを参照しない。
constexpr std::size_t ApprovalKey=18;
constexpr std::uint64_t ApprovalMask=std::uint64_t{1}<<ApprovalKey;
constexpr std::uint32_t AuthBoardId=0x46473136u;
static_assert(Physical[3*6]==ApprovalKey && Count<64,"FG16 approval position");

// 0126の設定HIDは固定マップの照会だけ。書込み許可や承認操作を提供しない。
class ReadOnlyMapping {
	keycore::Action actions_[2*Count]{};
	keycore::DynamicKeymap map_{actions_,2*Count,1};
	keycore::Configuration config_{map_,AuthBoardId};
	keycore::ConfigFeature feature_{config_};
public:
	ReadOnlyMapping(){
		for(std::size_t i=0;i<2*Count;++i){ actions_[i]=keycore::key(Usages[i]); }
	}
	ReadOnlyMapping(const ReadOnlyMapping&)=delete;
	ReadOnlyMapping& operator=(const ReadOnlyMapping&)=delete;
	void reset(){ feature_.reset(); }
	void set(const std::uint8_t* data,std::size_t size){ feature_.set(data,size,false,false); }
	std::size_t get(std::uint8_t* data,std::size_t size){ return feature_.get(data,size); }
};

template<class Port> class AuthKeyboard {
	Left<Port> left_;
	Scanner scan_;
	ReadOnlyMapping config_;
	std::uint32_t generation_=0,sampled_=0;
	bool online_=false,raw_=false,captured_=false;
	keycore::Debounce released_{};
public:
	explicit AuthKeyboard(Port& port,std::uint32_t sequence):left_(port,sequence){}
	bool configure(keycore::PresenceInput (*read)()){
		return keycore::configurePresence({{keycore::PresenceMode::Hold,ApprovalMask,1000},
			(std::uint64_t{1}<<Count)-1,false,false,read});
	}
	bool valid(bool online,std::uint32_t generation) const{
		return online && online_ && generation && generation==generation_;
	}
	keycore::PresenceInput input(std::uint32_t now,bool online,std::uint32_t generation) const{
		const bool trusted=valid(online,generation) && left_.localReady() && now-sampled_<=DebounceMs;
		return {raw_?ApprovalMask:0,false,trusted,false};
	}
	template<class Pins> void step(Pins& pins,std::uint32_t now,bool online,std::uint32_t generation){
		if(generation!=generation_ || online!=online_){
			generation_=generation; online_=online;
			left_.usb(online,now); config_.reset();
		}
		scan_.scan(pins,now);
		raw_=scan_.raw(ApprovalKey);
		sampled_=now;
		// 待機中に生じた短い押下も、取消後に通常入力として遅れて出さない。
		released_.update(!raw_,now,raw_?0:DebounceMs);
		if(released_.stable && released_.candidate && !scan_.keys()[ApprovalKey]){ captured_=false; }
		else if(keycore::presenceActive()){ captured_=true; }
		left_.step(now,scan_,captured_?ApprovalKey:Count);
	}
	void set(const std::uint8_t* data,std::size_t size,bool online,std::uint32_t generation){
		if(valid(online,generation)){ config_.set(data,size); }else{ config_.reset(); }
	}
	std::size_t get(std::uint8_t* data,std::size_t size,bool online,std::uint32_t generation){
		if(valid(online,generation)){ return config_.get(data,size); }
		config_.reset(); return 0;
	}
	const keycore::Report* pending() const{ return left_.pending(); }
	void accepted(){ left_.accepted(); }
	void retry(){ left_.retry(); }
	keycore::Report current() const{ return left_.current(); }
};
}
