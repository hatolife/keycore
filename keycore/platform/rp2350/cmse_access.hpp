#pragma once
#include "isolation.hpp"
#include <cstdint>
#include <mbedtls/platform_util.h>
#include <arm_cmse.h>
#if !defined(__ARM_FEATURE_CMSE) || (__ARM_FEATURE_CMSE & 2)==0
#error Secure Armv8-M CMSE build required
#endif
#if (defined(KEYCORE_CMSE_AN505_TEST) + defined(PICO_RP2350)) != 1
#error Select exactly one secure platform
#endif
#if defined(PICO_RP2350) && PICO_RP2350!=1
#error Invalid RP2350 selection
#endif

extern "C" std::uint8_t __keycore_ns_mailbox[];

namespace keycore { namespace rp2350 { namespace cmse_access {
// 保護側のcore0スレッドだけで全入口を直列化する。例外や他コアの排他には用いない。
inline bool eligible(){
	std::uint32_t ipsr;
	asm volatile("mrs %0, ipsr":"=r"(ipsr));
#ifdef PICO_RP2350
	// RP2350 SIO CPUID。Secure側の所有コアをcore0に限定する。
	if(*reinterpret_cast<volatile const std::uint32_t*>(0xd0000000u)!=0){ return false; }
#endif
	std::uint32_t control;
	asm volatile("mrs %0, control_ns":"=r"(control));
	return ipsr==0 && !(control&3u);
}

// 1回のSG呼出しを終えても、保護側が選んだ処理を通常側から切り替えさせない。
enum class Service : std::uint8_t { Closed, Fido, Tls };
class Window {
	static volatile Service& current(){
		static volatile Service selected=Service::Closed;
		return selected;
	}
	bool acquired_;
public:
	explicit Window(Service requested):acquired_((requested==Service::Fido || requested==Service::Tls) &&
		eligible() && current()==Service::Closed){
		if(acquired_){ current()=requested; asm volatile("":::"memory"); }
	}
	Window(const Window&)=delete;
	Window& operator=(const Window&)=delete;
	~Window(){ if(acquired_){ asm volatile("":::"memory"); current()=Service::Closed; } }
	explicit operator bool() const{ return acquired_; }
	static bool permits(Service requested){
		return (requested==Service::Fido || requested==Service::Tls) && current()==requested;
	}
};

class Entry {
	static volatile bool& busy(){
		// ヘッダーで定義した外部リンケージのinline関数なので全翻訳単位で1個を共有する。
		static volatile bool held=false;
		return held;
	}
	bool acquired_;
public:
	explicit Entry(Service service):acquired_(eligible() && Window::permits(service) && !busy()){
		if(acquired_){ busy()=true; asm volatile("":::"memory"); }
	}
	Entry(const Entry&)=delete;
	Entry& operator=(const Entry&)=delete;
	~Entry(){ if(acquired_){ asm volatile("":::"memory"); busy()=false; } }
	explicit operator bool() const{ return acquired_; }
};

template<class T> class Clear {
	T& value_;
public:
	explicit Clear(T& value):value_(value){}
	Clear(const Clear&)=delete;
	Clear& operator=(const Clear&)=delete;
	~Clear(){ mbedtls_platform_zeroize(&value_,sizeof(value_)); }
};

// 実機候補は固定位置に限る。AN505の小さい試験配置だけ別の基点を使う。
inline bool at(std::uintptr_t base,std::uint32_t offset){
#ifdef PICO_RP2350
	return base==Isolation::Mailbox+offset;
#elif defined(KEYCORE_CMSE_LAYOUT) || defined(KEYCORE_CMSE_VAULT)
	return base==0x80020000u+offset;
#else
	return base==0x80010000u+offset;
#endif
}
// 固定メールボックスのうち、入口ごとに指定された1領域だけを照合する。
inline volatile std::uint8_t* checked(std::uint32_t address,std::uint32_t size,bool write,
		std::uint32_t offset,std::uint32_t expected){
	const auto base=reinterpret_cast<std::uintptr_t>(__keycore_ns_mailbox);
	if(!at(base,0) || base%256 || offset>UINT32_MAX-base || address!=base+offset || !expected ||
		size!=expected || size-1>UINT32_MAX-address){ return nullptr; }
	if(!eligible()){ return nullptr; }
	const auto flags=CMSE_NONSECURE | (write?CMSE_MPU_READWRITE:CMSE_MPU_READ);
	return static_cast<volatile std::uint8_t*>(cmse_check_address_range(reinterpret_cast<void*>(address),size,flags));
}
}}}
