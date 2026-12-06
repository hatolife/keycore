#include "boot_role.hpp"
#include "slave_run.hpp"
#include <hardware/resets.h>
#include <hardware/regs/usb.h>
#include <hardware/structs/usb.h>
#include <pico/stdlib.h>
// TinyUSB開始前にUSBデータ線のホスト通信を観測し、USBハードウェアを初期状態へ戻す。
extern "C" void keycore_ss44_boot_role(){
	reset_block(RESETS_RESET_USBCTRL_BITS);
	unreset_block_wait(RESETS_RESET_USBCTRL_BITS);
	usb_hw->muxing=USB_USB_MUXING_TO_PHY_BITS | USB_USB_MUXING_SOFTCON_BITS;
	usb_hw->pwr=USB_USB_PWR_VBUS_DETECT_BITS | USB_USB_PWR_VBUS_DETECT_OVERRIDE_EN_BITS;
	usb_hw->main_ctrl=USB_MAIN_CTRL_CONTROLLER_EN_BITS;
	usb_hw->sie_ctrl=USB_SIE_CTRL_PULLUP_EN_BITS;
	ss44::BootRoleEvidence evidence;
	const auto start=to_ms_since_boot(get_absolute_time());
	bool master=false;
	while(to_ms_since_boot(get_absolute_time())-start<2000u){
		const bool reset=(usb_hw->sie_status & USB_SIE_STATUS_BUS_RESET_BITS)!=0;
		if(reset){ usb_hw_clear->sie_status=USB_SIE_STATUS_BUS_RESET_BITS; }
		if(evidence.sample(reset,static_cast<std::uint16_t>(usb_hw->sof_rd & USB_SOF_RD_BITS))){ master=true; break; }
		sleep_us(100);
	}
	usb_hw_clear->sie_ctrl=USB_SIE_CTRL_PULLUP_EN_BITS;
	reset_block(RESETS_RESET_USBCTRL_BITS);
	unreset_block_wait(RESETS_RESET_USBCTRL_BITS);
	if(!master){ ss44::runSlave(); }
	// ホストに切断を認識させてから通常のUSB初期化へ進む。
	sleep_ms(100);
}
