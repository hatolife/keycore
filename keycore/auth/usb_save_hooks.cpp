#include "usb_save_hooks.h"
#include <usb_save_events.hpp>
#include <hardware/sync.h>
#if defined(KEYCORE_OATH_HID) && KEYCORE_OATH_HID
#include "oath/usb_transfer.hpp"
#endif
namespace {
keycore::UsbSaveEvents events;
#if defined(KEYCORE_OATH_HID) && KEYCORE_OATH_HID
keycore::OathUsbTransfer oath;
#endif
// RP2040のUSB IRQとタスクはcore 0に限定する。割込み禁止区間ではFlashを操作しない。
struct InterruptLock {
	const std::uint32_t state=save_and_disable_interrupts();
	~InterruptLock(){ restore_interrupts(state); }
};
}
extern "C" void keycore_usb_stamp_event(bool setup,bool invalidate,uint32_t* generation,uint32_t* sequence){
	InterruptLock lock;
#if defined(KEYCORE_OATH_HID) && KEYCORE_OATH_HID
	if(invalidate){ oath.invalidateSession(); }
#endif
	const auto stamp=events.observe(setup,invalidate);
	*generation=stamp.generation; *sequence=stamp.setup;
}
extern "C" void keycore_usb_setup_event(uint32_t generation,uint32_t sequence,uint8_t type,uint8_t request,uint16_t value,uint16_t index,uint16_t length){
	InterruptLock lock; events.setup({generation,sequence},{type,request,value,index,length});
}
extern "C" void keycore_usb_transfer_event(uint32_t generation,uint32_t sequence,uint8_t endpoint,bool success,uint32_t bytes){
	InterruptLock lock; events.transfer({generation,sequence},endpoint,success,bytes);
}
extern "C" bool keycore_usb_save_response(uint8_t interface_number,const uint8_t* data,size_t size,uint32_t board,uint32_t token){
	InterruptLock lock; return events.response(interface_number,data,size,board,token);
}
extern "C" bool keycore_usb_save_consume(uint32_t board,uint32_t token){
	InterruptLock lock; return events.consume(board,token);
}
extern "C" void keycore_usb_save_invalidate(void){ InterruptLock lock; events.observe(false,true);
#if defined(KEYCORE_OATH_HID) && KEYCORE_OATH_HID
	oath.invalidateSession();
#endif
}
extern "C" void keycore_usb_save_traffic(bool control){ InterruptLock lock; events.traffic(control); }
extern "C" bool keycore_usb_save_permitted(uint32_t board,uint32_t token){ InterruptLock lock; return events.permitted(board,token); }
extern "C" void keycore_usb_save_revoke(void){ InterruptLock lock; events.revoke(); }
extern "C" bool keycore_usb_set_consume(uint8_t interface_number,size_t size){ InterruptLock lock; return events.consumeSet(interface_number,size); }
#if defined(KEYCORE_OATH_HID) && KEYCORE_OATH_HID
extern "C" uint64_t keycore_usb_oath_generation(void){ InterruptLock lock; return oath.generation(); }
extern "C" void keycore_usb_oath_invalidate_session(void){ InterruptLock lock; oath.invalidateSession(); }
extern "C" bool keycore_usb_oath_idle(void){ InterruptLock lock; return oath.idle(); }
extern "C" uint64_t keycore_usb_oath_arm(uint8_t endpoint,size_t size){ InterruptLock lock; return oath.arm(endpoint,size); }
extern "C" bool keycore_usb_oath_reject(uint64_t ticket){ InterruptLock lock; return oath.reject(ticket); }
extern "C" uint64_t keycore_usb_oath_stamp(uint8_t endpoint){ InterruptLock lock; return oath.stamp(endpoint); }
extern "C" void keycore_usb_oath_transfer(uint64_t ticket,uint8_t endpoint,bool success,uint32_t bytes){ InterruptLock lock; oath.transfer(ticket,endpoint,success,bytes); }
extern "C" keycore_usb_oath_status keycore_usb_oath_completion(uint64_t ticket){
	InterruptLock lock;
	switch(oath.completion(ticket)){
	case keycore::OathHidCompletion::Pending: return KEYCORE_USB_OATH_PENDING;
	case keycore::OathHidCompletion::Delivered: return KEYCORE_USB_OATH_DELIVERED;
	default: return KEYCORE_USB_OATH_FAILED;
	}
}
#endif
