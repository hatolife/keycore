#pragma once
#include <tusb.h>
#include <hardware/sync.h>
#include <usb_save_hooks.h>
#include <hid_output.hpp>
namespace keycore {
// 固定版TinyUSBのステージ済み転送通知を使用する。interface/endpointは同じ実キーボード記述子から供給する。
// core 0の単一タスク専用。通常送信側はOathKeyboardPortのblocked()を遵守し、USBタスクを再入させない。
template<class Session,class NormalIdle> class OathTinyUsbKeyboard {
	const std::uint8_t& interface_;
	const std::uint8_t endpoint_;
	Session session_; NormalIdle normalIdle_;
	struct InterruptLock { const std::uint32_t state=save_and_disable_interrupts(); ~InterruptLock(){ restore_interrupts(state); } };
public:
	OathTinyUsbKeyboard(const std::uint8_t& interfaceNumber,std::uint8_t endpoint,Session session,NormalIdle normalIdle):interface_(interfaceNumber),endpoint_(endpoint),session_(session),normalIdle_(normalIdle){}
	OathTinyUsbKeyboard(const OathTinyUsbKeyboard&)=delete;
	OathTinyUsbKeyboard& operator=(const OathTinyUsbKeyboard&)=delete;
	std::uint64_t session() const{ if(interface_==0xff || endpoint_<=0x80 || endpoint_>0x8f || !tud_mounted() || tud_suspended()){ return 0; } return session_(); }
	std::uint8_t protocol() const{ if(!session()){ return 0xff; } return tud_hid_n_get_protocol(interface_); }
	bool normalIdle() const{ return normalIdle_(); }
	bool ready() const{ return session() && !tud_task_event_ready() && keycore_usb_oath_idle() && tud_hid_n_ready(interface_); }
	std::uint64_t submit(std::uint64_t expected,std::uint8_t protocol,const std::uint8_t* bytes,std::size_t size){
		// 固定版TinyUSBのOSなし構成で、IRQによる世代失効と転送番号登録・同期送信を分離しない。
		InterruptLock lock;
		if(!expected || !bytes || !ready() || session()!=expected || this->protocol()!=protocol){ return 0; }
		const auto ticket=keycore_usb_oath_arm(endpoint_,size); if(!ticket){ return 0; }
		if(!tud_hid_n_report(interface_,0,bytes,static_cast<std::uint16_t>(size)) && keycore_usb_oath_reject(ticket)){ return 0; }
		return ticket;
	}
	OathHidCompletion completion(std::uint64_t ticket){
		switch(keycore_usb_oath_completion(ticket)){
		case KEYCORE_USB_OATH_PENDING: return OathHidCompletion::Pending;
		case KEYCORE_USB_OATH_DELIVERED: return OathHidCompletion::Delivered;
		default: return OathHidCompletion::Failed;
		}
	}
};
}
