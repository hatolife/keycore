#pragma once
#include "settings_control.hpp"
#include "history_flash.hpp"

namespace sss44 {
// ボード内部で採取する。時刻、割込み側EP0状態、FIDOと送信状態を外部の要求から構築しない。
struct SettingsObservation {
	std::uint32_t now=0;
	keycore::UsbControlEpoch epoch{};
	bool online=false,authIdle=false,keyboardReady=false,usbIdle=false;
};

// pauseはXIP有効の間に停止区間を確保し、resumeは同期完了後に解放する。
// 実際の消去・書込み中はSRAM/ROMの処理だけに制限し、各条件を保つことが必要。
struct SettingsPause {
	bool mutex=false,authIdle=false,core1Parked=false,dmaStopped=false,irqMasked=false;
	bool ramReady=false,xipReady=false,usbIdle=false,inputsReleased=false;
	bool valid() const{
		return mutex && authIdle && core1Parked && dmaStopped && irqMasked &&
			ramReady && xipReady && usbIdle && inputsReleased;
	}
};

template<class Device,class Owner> class SettingsDevice {
	Device& device_;
	Owner& owner_;
	bool fault_=false;
	template<class Operation> bool write(Operation operation){
		SettingsPause proof;
		if(fault_ || !device_.pause(proof)){ return false; }
		// 停止区間に入った後にも権限と入力を再取得する。拒否時も必ず解放する。
		HistoryLayout e;
		const bool ok=proof.valid() && onCore0() && evidence(e) && e.valid() &&
			owner_.finalCheck(e) && operation();
		if(!device_.resume()){ fault_=true; }
		return ok && !fault_;
	}
public:
	SettingsDevice(Device& device,Owner& owner):device_(device),owner_(owner){}
	bool onCore0() const{ return device_.onCore0(); }
	bool evidence(HistoryLayout& e){ return !fault_ && device_.evidence(e); }
	keycore::FlashEnter enter(){ return fault_?keycore::FlashEnter::Fault:device_.enter(); }
	bool leave(){ return device_.leave() && !fault_; }
	bool read(std::size_t addr,std::uint8_t* data,std::size_t n){ return !fault_ && device_.read(addr,data,n); }
	bool erase(std::size_t addr,std::size_t n){
		return write([&](){ return device_.erase(addr,n); });
	}
	bool program(std::size_t addr,const std::uint8_t* data,std::size_t n){
		return write([&](){ return device_.program(addr,data,n); });
	}
};
}
