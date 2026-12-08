#include <cstdint>
#include <tusb.h>
#include <device/dcd.h>
#include <hardware/sync.h>
#if defined(KEYCORE_OATH_HID) && KEYCORE_OATH_HID
#include "usb_save_hooks.h"
#endif
namespace {
// TinyUSBのIRQとタスクを同じcore 0で実行する。ISRでは世代番号とOTP転送追跡だけを失効させる。
volatile std::uint32_t generation=0;
void invalidate(){
	const auto irq=save_and_disable_interrupts(); ++generation;
#if defined(KEYCORE_OATH_HID) && KEYCORE_OATH_HID
	keycore_usb_oath_invalidate_session();
#endif
	restore_interrupts(irq);
}
}
extern "C" std::uint32_t keycore_usb_generation(void){ return generation; }
extern "C" void tud_event_hook_cb(std::uint8_t rhport,std::uint32_t eventid,bool in_isr){
	(void)rhport; (void)in_isr;
	if(eventid==DCD_EVENT_BUS_RESET || eventid==DCD_EVENT_UNPLUGGED || eventid==DCD_EVENT_SUSPEND || eventid==DCD_EVENT_RESUME){ invalidate(); }
}
extern "C" void tud_mount_cb(void){ invalidate(); }
extern "C" void tud_umount_cb(void){ invalidate(); }
extern "C" void tud_suspend_cb(bool remote_wakeup_en){ (void)remote_wakeup_en; invalidate(); }
extern "C" void tud_resume_cb(void){ invalidate(); }
