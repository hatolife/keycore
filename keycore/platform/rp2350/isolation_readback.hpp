#pragma once
#include "isolation.hpp"
#include <pico.h>
#include <hardware/regs/intctrl.h>
#include <hardware/structs/accessctrl.h>
#include <hardware/structs/mpu.h>
#include <hardware/structs/nvic.h>
#include <hardware/structs/otp.h>
#include <hardware/structs/psm.h>
#include <hardware/structs/resets.h>
#include <hardware/structs/sau.h>
#include <hardware/structs/scb.h>
#include <hardware/structs/sysinfo.h>

#if !KEYCORE_FG16 || !PICO_RP2350 || !PICO_RP2350A || !defined(__ARM_FEATURE_CMSE) || (__ARM_FEATURE_CMSE & 2)==0
#error Secure A4 FG16 inspection only
#endif

namespace keycore { namespace rp2350 {
namespace isolation_detail {
static_assert(ACCESSCTRL_ROM_OFFSET==0x14 && ACCESSCTRL_XIP_AUX_OFFSET==0xe8 &&
	ACCESSCTRL_SRAM4_OFFSET==0x14+4*Isolation::Sram4 && ACCESSCTRL_SRAM7_OFFSET==0x14+4*Isolation::Sram7 &&
	ACCESSCTRL_USBCTRL_OFFSET==0x14+4*Isolation::Usb && USBCTRL_IRQ==14,"unexpected ACCESSCTRL layout");
static_assert((ACCESSCTRL_SRAM4_CORE0_BITS|ACCESSCTRL_SRAM4_SP_BITS)==Isolation::Protected &&
	(ACCESSCTRL_USBCTRL_CORE0_BITS|ACCESSCTRL_USBCTRL_SP_BITS|ACCESSCTRL_USBCTRL_NSP_BITS)==Isolation::Shared,
	"unexpected permission bits");
static_assert((OTP_CRITICAL_RISCV_DISABLE_BITS|OTP_CRITICAL_DEBUG_DISABLE_BITS|
	OTP_CRITICAL_SECURE_DEBUG_DISABLE_BITS|OTP_CRITICAL_SECURE_BOOT_ENABLE_BITS)==0x20007 &&
	OTP_DEBUGEN_LOCK_BITS==0x10f,"unexpected OTP status layout");

inline bool readMemory(mpu_hw_t* regs,Isolation::Map& map){
	map.attributes={{regs->mair[0],regs->mair[1]}};
	return readMap(regs,map,0x800);
}
inline std::uint32_t romVersion(){
	// RP2350データシート表464。低位のROMをCのnullポインタ経由で読まない。
	std::uint32_t value;
	asm volatile("ldrb %0, [%1]":"=r"(value):"r"(0x13u):"memory");
	return value;
}
}

// Secure起動直後の単一所有者。OTPから状態レジスタ以外を読まない。
inline Isolation::Result inspectIsolation(){
	using namespace isolation_detail;
	using Result=Isolation::Result;
	Isolation::Snapshot s{};
	s.core=get_core_num(); s.handler=__get_current_exception();
	asm volatile("mrs %0, control":"=r"(s.secureControl));
	asm volatile("mrs %0, primask":"=r"(s.masked));
	if(s.core || s.handler || s.secureControl || !s.masked){ return Result::Processor; }
	s.lock=accessctrl_hw->lock; s.forceNs=accessctrl_hw->force_core_ns;
	for(unsigned i=0;i<2;++i){ s.gpio[i]=accessctrl_hw->gpio_nsmask[i]; }
	for(unsigned i=0;i<s.permissions.size();++i){
		const auto address=ACCESSCTRL_BASE+ACCESSCTRL_ROM_OFFSET+4u*i;
		s.permissions[i]=*reinterpret_cast<volatile const std::uint32_t*>(address);
		// 後段で読めないレジスタを参照しない。
		if((s.permissions[i]&Isolation::Protected)!=Isolation::Protected){ return Result::Access; }
	}
	s.chip=sysinfo_hw->chip_id;
	s.rom=romVersion();
	s.critical=otp_hw->critical; s.debug=otp_hw->debugen; s.debugLock=otp_hw->debugen_lock;
	s.arch=otp_hw->archsel; s.archStatus=otp_hw->archsel_status;
	s.core1Off=!!(psm_hw->frce_off&PSM_FRCE_OFF_PROC1_BITS);
	s.core1On=!!(psm_hw->frce_on&PSM_FRCE_ON_PROC1_BITS);
	s.core1Done=!!(psm_hw->done&PSM_DONE_PROC1_BITS);
	s.dmaReset=!!(resets_hw->reset&RESETS_RESET_DMA_BITS);
	s.dmaReady=!!(resets_hw->reset_done&RESETS_RESET_DONE_DMA_BITS);
	for(unsigned i=0;i<2;++i){
		s.itns[i]=nvic_hw->itns[i]; s.enabled[i]=nvic_hw->iser[i];
		s.pending[i]=nvic_hw->ispr[i]; s.active[i]=nvic_hw->iabr[i];
	}
	s.aircr=scb_hw->aircr; s.nsacr=scb_hw->nsacr;
	s.secureVectors=scb_hw->vtor; s.nsVectors=scb_ns_hw->vtor;
	asm volatile("mrs %0, msp":"=r"(s.secureStack)::"memory");
	asm volatile("mrs %0, msplim":"=r"(s.secureLimit));
	asm volatile("mrs %0, control_ns":"=r"(s.nsControl));
	asm volatile("mrs %0, msp_ns":"=r"(s.nsStack));
	asm volatile("mrs %0, msplim_ns":"=r"(s.nsLimit));
	if(!readMap(sau_hw,s.sau,8)){ return Result::Attribution; }
	if(!readMemory(mpu_hw,s.secure) || !readMemory(mpu_ns_hw,s.nonsecure)){ return Result::Memory; }
	if(accessctrl_hw->lock!=s.lock){ return Result::Access; }
	return Isolation::checkWithVectors(s,[](std::uint32_t address){
		return *reinterpret_cast<volatile const std::uint32_t*>(address);
	});
}
}}
