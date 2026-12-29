// 0093。Secure側だけにリンクする。設定・登録・削除・署名原文・チップ制御はNSへ公開しない。
#include "cmse_assertion.h"
#include "assertion_gateway.hpp"
#include <arm_cmse.h>
#if !defined(__ARM_FEATURE_CMSE) || (__ARM_FEATURE_CMSE & 2)==0
#error Secure Armv8-M CMSE build required
#endif
#if (defined(KEYCORE_CMSE_AN505_TEST) + defined(PICO_RP2350)) != 1
#error Select exactly one secure platform
#endif

extern "C" std::uint8_t __keycore_ns_mailbox[];
namespace {
using namespace keycore::rp2350;
static_assert(sizeof(AssertionPacket)==104 && sizeof(AssertionReply)==73,"unexpected wire ABI");
bool thread(){
	std::uint32_t ipsr;
	asm volatile("mrs %0, ipsr":"=r"(ipsr));
#ifdef PICO_RP2350
	// RP2350 SIO CPUID。Secure側の所有コアをcore0に限定する。
	if(*reinterpret_cast<volatile const std::uint32_t*>(0xd0000000u)!=0){ return false; }
#endif
	return ipsr==0;
}
volatile std::uint8_t* checked(std::uint32_t address,std::uint32_t size,bool write){
	const auto base=reinterpret_cast<std::uintptr_t>(__keycore_ns_mailbox);
	if(base%256 || base>UINT32_MAX-255 || address!=base+(write?128u:0u) ||
		size!=(write?sizeof(AssertionReply):sizeof(AssertionPacket))){ return nullptr; }
	std::uint32_t control;
	asm volatile("mrs %0, control_ns":"=r"(control));
	const auto flags=CMSE_NONSECURE | (write?CMSE_MPU_READWRITE:CMSE_MPU_READ) |
		((control&1u)?CMSE_MPU_UNPRIV:0);
	return static_cast<volatile std::uint8_t*>(cmse_check_address_range(reinterpret_cast<void*>(address),size,flags));
}
}

extern "C" __attribute__((cmse_nonsecure_entry)) std::uint32_t keycore_assertion_begin(
		std::uint32_t address,std::uint32_t bytes){
	if(!cmse_nonsecure_caller() || !thread()){ return 0; }
	const auto* input=checked(address,bytes,false);
	if(!input){ return 0; }
	AssertionPacket packet;
	for(std::size_t i=0;i<packet.size();++i){ packet[i]=input[i]; }
	// 共有領域を再読出しせず、Secure側のコピーだけを検証する。
	return secureBegin(packet);
}
extern "C" __attribute__((cmse_nonsecure_entry)) std::uint32_t keycore_assertion_poll(
		std::uint32_t ticket,std::uint32_t address,std::uint32_t bytes){
	if(!cmse_nonsecure_caller() || !thread() || !checked(address,bytes,true)){ return 0; }
	AssertionReply reply{};
	const auto result=securePoll(ticket,reply);
	auto* output=checked(address,bytes,true);
	if(!output){ return 0; }
	const bool ok=result==2 && reply[0] && reply[0]<reply.size();
	for(std::size_t i=0;i<reply.size();++i){ output[i]=ok && i<=reply[0]?reply[i]:0; }
	return ok?2:(result==1?1:0);
}
