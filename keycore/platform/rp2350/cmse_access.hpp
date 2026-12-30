#pragma once
#include <cstdint>
#include <arm_cmse.h>
#if !defined(__ARM_FEATURE_CMSE) || (__ARM_FEATURE_CMSE & 2)==0
#error Secure Armv8-M CMSE build required
#endif
#if (defined(KEYCORE_CMSE_AN505_TEST) + defined(PICO_RP2350)) != 1
#error Select exactly one secure platform
#endif

extern "C" std::uint8_t __keycore_ns_mailbox[];

namespace keycore { namespace rp2350 { namespace cmse_access {
inline bool thread(){
	std::uint32_t ipsr;
	asm volatile("mrs %0, ipsr":"=r"(ipsr));
#ifdef PICO_RP2350
	// RP2350 SIO CPUID。Secure側の所有コアをcore0に限定する。
	if(*reinterpret_cast<volatile const std::uint32_t*>(0xd0000000u)!=0){ return false; }
#endif
	return ipsr==0;
}
// 固定メールボックスのうち、入口ごとに指定された1領域だけを照合する。
inline volatile std::uint8_t* checked(std::uint32_t address,std::uint32_t size,bool write,
		std::uint32_t offset,std::uint32_t expected){
	const auto base=reinterpret_cast<std::uintptr_t>(__keycore_ns_mailbox);
	if(!base || base%256 || offset>UINT32_MAX-base || address!=base+offset || !expected ||
		size!=expected || size-1>UINT32_MAX-address){ return nullptr; }
	std::uint32_t control;
	asm volatile("mrs %0, control_ns":"=r"(control));
	const auto flags=CMSE_NONSECURE | (write?CMSE_MPU_READWRITE:CMSE_MPU_READ) |
		((control&1u)?CMSE_MPU_UNPRIV:0);
	return static_cast<volatile std::uint8_t*>(cmse_check_address_range(reinterpret_cast<void*>(address),size,flags));
}
}}}
