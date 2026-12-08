#pragma once
#include <transport.hpp>
namespace keycore {
// Portは単線物理層を提供し、各stepで有限個のバイトだけを処理する。
template<std::size_t N,class Port> class SplitBusMaster {
	using Frame=SplitFrame<N>;
	using Read=typename Port::ReadResult;
	Port& port_;
	SplitMasterPort<N> link_;
	std::uint32_t interval_, quiet_, lastPoll_=0, lastRx_=0;
	bool polled_=false, received_=false;
	std::uint8_t debounceMs_=0;
	void transmit(){ link_.transmit([&](std::uint8_t v){ return port_.write(v); },[&](){ return port_.drained(); },16); }
public:
	SplitBusMaster(Port& port,std::size_t offset,std::uint32_t interval,std::uint32_t quiet,std::uint32_t txTimeout,std::uint32_t replyTimeout,std::uint32_t linkTimeout,std::uint32_t sequence,bool requestRawRelease=false,bool cancelReleased=false):port_(port),link_(offset,txTimeout,replyTimeout,linkTimeout,sequence,requestRawRelease,cancelReleased),interval_(interval),quiet_(quiet){}
	bool remoteReleased(std::uint32_t now) const{ return link_.remoteReleased(now); }
	bool remoteRawReleased(std::uint32_t now) const{ return link_.remoteRawReleased(now); }
	bool remoteRawActive(std::uint32_t now) const{ return link_.remoteRawActive(now); }
	SplitReleaseState remoteRawState(std::uint32_t now) const{ return link_.remoteRawState(now); }
	bool remoteRawReleased(std::uint32_t now,std::uint8_t desired) const{ return desired==debounceMs_ && remoteRawReleased(now); }
	// 要求設定が変われば旧応答を無効化し、新しいPollへの応答を待つ。
	template<class Emit> void step(std::uint32_t now,Emit emit,std::uint8_t debounceMs=0){
		if(debounceMs!=debounceMs_){ link_.reset(); port_.abort(); debounceMs_=debounceMs; lastRx_=now; received_=true; }
		if(link_.tick(now,emit)){ port_.abort(); lastRx_=now; received_=true; return; }
		if(link_.transmitting()){ transmit(); return; }
		bool empty=false;
		for(unsigned i=0;i<32;++i){
			std::uint8_t byte=0; const auto result=port_.read(byte);
			if(result==Read::Empty){ empty=true; break; }
			lastRx_=now; received_=true;
			if(result==Read::Fault){ link_.reset(); return; }
			link_.receive(byte,now,emit);
		}
		if(!empty || (polled_ && now-lastPoll_<interval_) || (received_ && now-lastRx_<quiet_)){ return; }
		if(!link_.poll(now,debounceMs_)){ return; }
		polled_=true; lastPoll_=now;
		if(!port_.beginTx(Frame::Size)){ link_.reset(); return; }
		transmit();
	}
};
// 最終受信から返信まで待ち、送信権が得られない場合は期限内だけ再試行する。
template<std::size_t N,class Port> class SplitBusSlave {
	using Frame=SplitFrame<N>;
	using Read=typename Port::ReadResult;
	Port& port_;
	SplitSlavePort<N> link_;
	std::uint32_t quiet_, requested_=0;
	bool sending_=false;
	void transmit(){ if(link_.transmit([&](std::uint8_t v){ return port_.write(v); },[&](){ return port_.drained(); },16)){ sending_=false; } }
public:
	SplitBusSlave(Port& port,std::uint32_t quiet,std::uint32_t txTimeout):port_(port),link_(txTimeout),quiet_(quiet){}
	template<class Configure> void step(std::uint32_t now,const typename Frame::Keys& keys,bool rawReleased,Configure configure){
		if(link_.tick(now)){ port_.abort(); sending_=false; return; }
		if(sending_){ transmit(); return; }
		bool empty=false;
		for(unsigned i=0;i<32;++i){
			std::uint8_t byte=0; const auto result=port_.read(byte);
			if(result==Read::Empty){ empty=true; break; }
			if(result==Read::Fault || link_.transmitting()){ link_.reset(); port_.abort(); return; }
			if(link_.receive(byte,keys,now,rawReleased,configure)){ requested_=now; }
		}
		if(!empty || !link_.transmitting() || now-requested_<quiet_ || !port_.beginTx(Frame::Size)){ return; }
		sending_=true; transmit();
	}
	void step(std::uint32_t now,const typename Frame::Keys& keys,bool rawReleased=false){ step(now,keys,rawReleased,[](std::uint8_t ms,std::uint32_t){ return !ms; }); }
};
}
