#pragma once
#if !defined(KEYCORE_OATH_HID) || !KEYCORE_OATH_HID || !defined(SS44_OATH_HID_PREVIEW) || !defined(SS44_LOCAL_CAPTURE_PREVIEW)
#error SS44 OATH requires explicit local capture and tracked USB transfers
#endif
#include "oath_cycle.hpp"
#include <hid_keyboard_port.hpp>
#include <hid_session.hpp>
#include <oath_tinyusb_keyboard.hpp>
#include <keycore/manager_write_coordinator.hpp>
namespace ss44 {
// 保護基盤を持つ構成だけで使用する。同じUSB世代と共有排他を捕捉・配送・全解放に通す。
// USBタスクと同じ単一文脈で使い、通常キー・マクロを送る前に必ずallowNormalReportを呼ぶ。
template<std::size_t Capacity,class Master,class Service,class Port> class OathUsbRuntime {
#ifdef SS44_NKRO_PREVIEW
	static constexpr bool Nkro=true;
#else
	static constexpr bool Nkro=false;
#endif
	struct Generation { std::uint64_t operator()() const{ return keycore_usb_oath_generation(); } };
	struct Idle {
		Master& master;
		bool operator()() const{ return master.oathLogicalIdle(); }
	};
	using Backend=keycore::OathTinyUsbKeyboard<Generation,Idle>;
	using Keyboard=keycore::OathKeyboardPort<Nkro,Backend>;
	using Session=keycore::OathHidSession<Keyboard,keycore::ManagerWriteCoordinator>;
	Port& port_;
	const bool bound_;
	Backend backend_;
	Keyboard keyboard_;
	Session session_;
	OathCycle<Capacity,Master,Service,Session> cycle_;
	bool observed_=false,trusted_=false;
	// 保護条件を失ったら再解除まで既存の要求を復活させない。通常HIDの排他は全解放まで維持する。
	void pollTrust(){
		const bool trusted=bound_ && port_.protectedReady();
		if((!observed_ || trusted_) && !trusted){ cycle_.reset(); }
		observed_=true;
		trusted_=trusted;
	}
	bool eligible(){ return trusted_ && port_.protectedReady() && port_.eligible(); }
public:
	OathUsbRuntime(Master& master,Service& service,keycore::ManagerWriteCoordinator& coordinator,Port& port,const std::uint8_t& interfaceNumber):
		port_(port),bound_(service.usesCoordinator(coordinator)),backend_(interfaceNumber,keycore_oath_keyboard_endpoint(),Generation{},Idle{master}),
		keyboard_(backend_),session_(keyboard_,coordinator),cycle_(master,service,session_){}
	// 記述子側で変更され得るため、インターフェース番号は長寿命の参照に限定する。
	OathUsbRuntime(Master&,Service&,keycore::ManagerWriteCoordinator&,Port&,const std::uint8_t&&)=delete;
	OathUsbRuntime(const OathUsbRuntime&)=delete;
	OathUsbRuntime& operator=(const OathUsbRuntime&)=delete;
	bool bound() const{ return bound_; }
	bool blocked() const{ return cycle_.blocked(); }
	void beforeScan(){
		if(!bound_){ return; }
		pollTrust();
		cycle_.beforeScan(port_.clock(),port_.reservedKeys(),[&](){return port_.clock();},[&](){return backend_.session();},
			[&](){return eligible();},[&](){return port_.remote();});
	}
	bool afterScan(){
		if(!bound_){ return false; }
		pollTrust();
		return cycle_.afterScan([&](){return port_.clock();},[&](){return backend_.session();},
			[&](){return eligible();},[&](){return port_.remote();});
	}
	bool allowNormalReport(){
		if(!bound_){ return backend_.session()!=0 && !blocked(); }
		pollTrust();
		return cycle_.allowNormalReport([&](){return port_.clock();},[&](){return backend_.session();},
			[&](){return eligible();},[&](){return port_.remote();});
	}
	template<class ReadNormal> std::uint16_t getReport(std::uint8_t* out,std::uint16_t capacity,ReadNormal readNormal){
		if(!bound_){ return 0; }
		pollTrust();
		return cycle_.getReport(backend_.session(),out,capacity,readNormal);
	}
};
}
