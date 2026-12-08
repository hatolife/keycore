#pragma once
#include "config_notice.hpp"
namespace keycore {
enum class MonoLedDrive : std::uint8_t { Disabled, PushPull };
struct MonoLedBoard {
	unsigned pin=30;
	bool activeHigh=true;
	MonoLedDrive drive=MonoLedDrive::Disabled;
	std::uint32_t ownedPins=0, reservedPins=0;
	bool valid() const{
		return drive==MonoLedDrive::PushPull && pin<30 && (ownedPins & (1u<<pin)) && !(reservedPins & (1u<<pin));
	}
};
// 通知専用GPIOを単一実行文脈で扱う。競合・所有喪失・駆動失敗後は再取得しない。
template<class Port> class MonoLedNotice {
	Port& port_;
	const MonoLedBoard board_;
	enum class State { Initial, Owned, Fault } state_=State::Initial;
	bool fail(){ state_=State::Fault; return false; }
public:
	MonoLedNotice(Port& port,MonoLedBoard board):port_(port),board_(board){}
	MonoLedNotice(const MonoLedNotice&)=delete;
	MonoLedNotice& operator=(const MonoLedNotice&)=delete;
	// 上位通知がある場合は設定通知を隠す。上位フレームがない場合は消灯する。
	bool update(ConfigNotice notice,const ConfigNoticePolicy& policy,std::uint32_t now,bool higherPriority,const ConfigNoticeFrame* higherFrame=nullptr){
		if(state_==State::Fault || !board_.valid()){ return fail(); }
		ConfigNoticeFrame frame;
		const bool config=configNoticeFrame(notice,policy,now,higherPriority,frame);
		if(higherPriority && higherFrame){ frame=*higherFrame; }
		if(state_==State::Initial && !config && !(higherPriority && higherFrame)){ return false; }
		if(port_.conflict(board_.pin)){ return fail(); }
		if(state_==State::Initial){
			if(!port_.unclaimed(board_.pin) || !port_.configure(board_.pin,!board_.activeHigh)){ return fail(); }
			state_=State::Owned;
		}
		if(!port_.owned(board_.pin)){ return fail(); }
		const bool on=frame.color!=0 && frame.brightness!=0;
		if(!port_.write(board_.pin,on==board_.activeHigh)){ return fail(); }
		return true;
	}
};
}
