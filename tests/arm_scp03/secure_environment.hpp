#pragma once
#include "../cmse/exit.hpp"
#include "../arm_common/report.hpp"
#define CHECK(x) do { if(!(x)){ report("failed_check",__LINE__); finish(1); } }while(false)
#define REQUIRE CHECK
#include "../arm_common/pool.hpp"
#include "../element_cmse.hpp"
#include "trace_port.hpp"
#include "../../keycore/platform/rp2350/cmse_assertion.h"
#include "../../keycore/platform/rp2350/cmse_access.hpp"

extern "C" const std::uint8_t _binary_protected_bin_start[],_binary_protected_bin_end[],__trial[];
extern "C" volatile std::uint32_t stack_bottom[4096];

namespace {
volatile Word& reg(Word address){ return *reinterpret_cast<volatile Word*>(address); }
Word trial(){ return reinterpret_cast<Word>(__trial); }
}
#include "../cmse/isolation.hpp"

namespace {
Pool pool;
extern "C" void* __wrap_calloc(std::size_t count,std::size_t n){ return pool.alloc(count,n); }
extern "C" void __wrap_free(void* p){ if(p){ pool.release(p); } }
constexpr Word GenerateBytes=879,SignBytes=892;
alignas(Provision) Byte area[sizeof(Provision)];
typedef void (*Entry)() __attribute__((cmse_nonsecure_call));
void metrics(Word bytes){
	CHECK(!pool.live && pool.peak);
	CHECK(std::all_of(pool.heap,pool.heap+sizeof(pool.heap),[](Byte b){ return !b; }));
	Word unused=0;
	while(unused<4096 && stack_bottom[unused]==0xaabbccdd){ ++unused; }
	const Word stack=(4096-unused)*4;
	CHECK(stack && stack<=14336);
	report("cmse_trial",trial()); report("cmse_stack",stack); report("cmse_heap",pool.peak*Pool::Unit);
	report("cmse_i2c",bytes);
}
void enter(){
	checkStacks(false);
	CHECK(!keycore_assertion_begin(0x80020000,104) && !keycore_assertion_poll(1,0x80020080,73));
	const auto entry=reinterpret_cast<Entry>(reg(0x80000004)&~1u);
	cmse_access::Window grant(cmse_access::Service::Fido);
	CHECK(grant);
	entry();
	finish(104);
}
}
