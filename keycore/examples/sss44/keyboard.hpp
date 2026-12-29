#pragma once
#include "board.hpp"
#include <keyboard_hid.hpp>

namespace sss44 {
// 印字可能な44個の異なるUsageだけを使う。左は各行を反転して目視順に並べる。
constexpr std::uint8_t Usages[]={
	9,8,7,6,5,4, 21,20,19,18,17,16, 33,32,31,30,29,28, 47,46,45,44,
	10,11,12,13,14,15, 22,23,24,25,26,27, 34,35,36,37,38,39, 48,49,51,52
};
static_assert(sizeof(Usages)==2*Count,"usage count");

template<class Port> class Left {
	keycore::SplitBusMaster<Count,Port> bus_;
	keycore::Hid hid_{};
	keycore::ReportQueue queue_{};
	Keys local_{},remote_{};
	bool connected_=false,localReady_=false,remoteReady_=false;
	std::uint32_t since_=0;
	void change(Keys& keys,std::size_t i,bool down,std::size_t offset){
		if(keys[i]==down){ return; }
		keys[i]=down;
		hid_.apply(keycore::key(Usages[offset+i]),down);
	}
	void clearRemote(){
		for(std::size_t i=0;i<Count;++i){ change(remote_,i,false,Count); }
		remoteReady_=false;
	}
public:
	explicit Left(Port& port,std::uint32_t sequence):bus_(port,Count,12,2,8,24,LinkMs,sequence,true,true){}
	// USBの再列挙・サスペンドをまたいでキューや解放の証拠を再利用しない。
	void usb(bool connected,std::uint32_t now){
		connected_=connected; since_=now;
		localReady_=false;
		for(std::size_t i=0;i<Count;++i){ change(local_,i,false,0); }
		clearRemote();
		queue_.push({}); queue_.resync();
	}
	bool localReady() const{ return localReady_; }
	void step(std::uint32_t now,const Scanner& scan,std::size_t suppressed=Count){
		bool lost=false;
		bus_.step(now,[&](keycore::Event e){
			if(e.cancel){ lost=true; return; }
			if(remoteReady_ && e.key>=Count && e.key<2*Count){ change(remote_,e.key-Count,e.down,Count); }
		});
		if(!connected_){ return; }
		if(lost){ clearRemote(); }
		if(!remoteReady_ && now-since_>=LinkMs && bus_.remoteRawReleased(now)){ remoteReady_=true; }
		if(!localReady_ && scan.released()){ localReady_=true; }
		if(localReady_){
			for(std::size_t i=0;i<Count;++i){ change(local_,i,scan.keys()[i] && i!=suppressed,0); }
		}
		queue_.push(hid_.report());
		if(lost){ queue_.resync(); }
	}
	const keycore::Report* pending() const{ return connected_?queue_.front():nullptr; }
	void accepted(){ queue_.pop(); }
	void retry(){ queue_.resync(); }
	keycore::Report current() const{ return hid_.report(); }
};
}
