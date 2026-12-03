#pragma once
#include "config_permission.hpp"
namespace ss44 {
// 競合や所有喪失後は再初期化せず、起動し直すまで設定入力を無効にする。
template<class Port> class ConfigGpio {
	Port& port_;
	enum class State { Initial, Owned, Fault } state_=State::Initial;
	ConfigPinState fail(){ state_=State::Fault; return ConfigPinState::Unavailable; }
public:
	explicit ConfigGpio(Port& port):port_(port){}
	// 書込み直前には既存の所有状態だけを検査し、GPIOの初期化や再設定を行わない。
	ConfigPinState readOwned(){
		if(state_!=State::Owned){ return ConfigPinState::Unavailable; }
		if(port_.conflict() || !port_.owned()){ return fail(); }
		if(port_.pressed()){ return ConfigPinState::Pressed; }
		return ConfigPinState::Released;
	}
	ConfigPinState sample(){
		if(state_==State::Fault){ return ConfigPinState::Unavailable; }
		if(port_.conflict()){ return fail(); }
		if(state_==State::Initial){
			if(!port_.unclaimed()){ return fail(); }
			port_.configure(); state_=State::Owned;
		}
		if(!port_.owned()){ return fail(); }
		if(port_.pressed()){ return ConfigPinState::Pressed; }
		return ConfigPinState::Released;
	}
};
}
