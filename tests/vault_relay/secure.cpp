#include "../arm_vault/fixture.hpp"
#include "../../keycore/platform/rp2350/cmse_tls.h"
#include "../../keycore/platform/rp2350/cmse_access.hpp"
#include <mbedtls/platform_time.h>

#undef REQUIRE
#define REQUIRE(x) do { if(!(x)){ report("failed_check",__LINE__); finish(1); } }while(false)
namespace {
void check(int rc,Word line){ if(rc){ report("tls_error",static_cast<Word>(-rc)); report("at_line",line); finish(2); } }
volatile Word& reg(Word address){ return *reinterpret_cast<volatile Word*>(address); }
}
#define TLS_CHECK(x) check((x),__LINE__)
#include "../arm_common/pool.hpp"
#include "../cmse/isolation.hpp"
#include "device.hpp"

namespace {
#ifdef KEYCORE_VAULT_RELAY_ANCHORS
FixedPool<3*640> pool;
#else
Pool pool;
#endif
Word attempts,failAt;
extern "C" void* __wrap_calloc(std::size_t count,std::size_t size){
	return ++attempts==failAt?nullptr:pool.alloc(count,size);
}
extern "C" void __wrap_free(void* ptr){ if(ptr){ pool.release(ptr); } }
Word utc,elapsed;
extern "C" mbedtls_ms_time_t mbedtls_ms_time(){ return ++elapsed; }
mbedtls_time_t currentTime(mbedtls_time_t* out){ if(out){ *out=utc; } return utc; }
alignas(Device) Byte state[sizeof(Device)];
alignas(Session) Byte session[sizeof(Session)];
Session* active=nullptr;
Word idleCalls;
void closeSession(Word baseline){
	active->~Session(); active=nullptr;
	mbedtls_platform_zeroize(session,sizeof session);
	REQUIRE(pool.live==baseline);
}
}
#ifdef KEYCORE_VAULT_RELAY_ANCHORS
#include "anchor_cmse.hpp"
#endif
namespace keycore { namespace rp2350 {
TlsProgress secureTlsStep(const TlsFrame& in,TlsFrame& out){
	if(!active){ ++idleCalls; return TlsProgress::Denied; }
#ifdef KEYCORE_VAULT_RELAY_ANCHORS
	REQUIRE(!inStep);
	inStep=true;
	const auto status=active->next(in,out);
	inStep=false;
	return status;
#else
	return active->next(in,out);
#endif
}
}}

extern "C" volatile Word stack_bottom[4096];
#ifdef KEYCORE_CMSE_SERVICES
extern "C" void run_fido(Word selected);
#endif
extern "C" void test(){
	REQUIRE(!keycore_tls_step(0x80020800,0x80020c00,1024));
	// この試験に限り、通常側の入口をベクタから選ぶ。試験条件は保護側が指定する。
	typedef Word (*Entry)(Word) __attribute__((cmse_nonsecure_call));
	auto entry=reinterpret_cast<Entry>(reg(0x80000004)&~1u);
	auto relay=[&](Word trial){
		cmse_access::Window grant(cmse_access::Service::Tls);
		REQUIRE(grant);
		return entry(trial);
	};
	constexpr Word bottom=0x8003e000,top=0x80040000;
	REQUIRE(reg(0x80000000)==top);
	auto* nsStack=reinterpret_cast<volatile Word*>(bottom);
	for(unsigned i=0;i<2048;++i){ nsStack[i]=0x5566aabbu; }
	checkStacks(false);
	// 認証・登録用の先頭1 KiBとアンカー領域直後に番兵を置く。
	auto* auth=reinterpret_cast<volatile Byte*>(0x80020000);
	for(unsigned i=0;i<1024;++i){ auth[i]=0x5a; }
	reg(0x80020600)=0x5555aaaa;
	// アドレスと長さが正しくても、MPUの許可不足なら保護側の処理まで届かない。
	auto n=Policy::memory(false);
	n.regions[0]=Policy::execute(0x80000000,0x80020000);
	n.regions[1]=Policy::data(0x80020000,0x80020c00);
	n.regions[4]=Policy::data(0x80020c00,0x80021000);
	n.regions[4].base|=4;
	n.regions[5]=Policy::data(0x80021000,top);
	install(0xe002ed90,n,false);
	REQUIRE(!relay(0) && !idleCalls);
	n.regions[1]=Policy::data(0x80020000,0x80020be0);
	n.regions[4]=Policy::data(0x80020c00,top);
	n.regions[5]={};
	install(0xe002ed90,n,false);
	REQUIRE(!relay(0) && !idleCalls);
	n.regions[1]=Policy::data(0x80020000,top);
	n.regions[4]={};
	install(0xe002ed90,n,false);
	auto& input=*reinterpret_cast<Material*>(0x101a0000);
	utc=input.epoch;
	TLS_CHECK(mbedtls_platform_set_time(currentTime));
	auto& d=*new(state) Device(input);
	d.seed(input);
	REQUIRE(vault_directory::zero(reinterpret_cast<Byte*>(&input),sizeof input));
	const Word baseline=pool.live;
	for(Word i=1;i<=8;++i){
		active=new(session) Session(d,90+i);
		failAt=attempts+i;
		REQUIRE(!active->start() && attempts>=failAt && !active->monitor.held);
		failAt=0;
		closeSession(baseline);
	}
	for(Word n=d.first();n<=Trials;++n){
		active=new(session) Session(d,n);
		REQUIRE(active->start()==(n!=NoTime));
#ifdef KEYCORE_CMSE_SERVICES
		if(n==d.first()){
			// 3接続の作業領域を保持したまま、通常側をFIDO処理にだけ入れる。
			const Word live=pool.live,allocated=pool.allocations;
			const auto owner=d.user.head,body=d.remote.head;
			REQUIRE(live>baseline && active->monitor.held && d.live() && !reg(0xe000ed88));
			run_fido(d.lose?1u:d.delay?26u:19u);
			REQUIRE(pool.live==live && pool.allocations>allocated && active->monitor.held && d.live());
			REQUIRE(d.user.head==owner && d.remote.head==body && !active->policy.used && !active->policy.authorized);
			REQUIRE(!cmse_access::Window::permits(cmse_access::Service::Fido));
			checkStacks(false);
			report("live_before_fido",live*Pool::Unit);
			report("fido_allocations",pool.allocations-allocated);
		}
#endif
		const auto done=relay(n);
		REQUIRE(done==active->complete);
		active->verify();
		closeSession(baseline);
	}
#ifdef KEYCORE_VAULT_RELAY_ANCHORS
	REQUIRE(trips>inside && inside && !idleCalls);
	report("relay_anchor_calls",trips);
	report("relay_nested_calls",inside);
#endif
	for(unsigned i=0;i<1024;++i){ REQUIRE(auth[i]==0x5a); }
	REQUIRE(reg(0x80020600)==0x5555aaaa);
	report("relay_owner",d.user.head.revision);
	d.~Device();
	mbedtls_platform_zeroize(state,sizeof state);
	REQUIRE(!pool.live && vault_directory::zero(pool.heap,sizeof pool.heap));
#ifdef KEYCORE_CMSE_SERVICES
	REQUIRE(!reg(0xe000ed88) && !cmse_access::Window::permits(cmse_access::Service::Tls));
	checkStacks(false);
#endif
	Word freeNs=0;
	while(freeNs<2048 && nsStack[freeNs]==0x5566aabbu){ ++freeNs; }
	report("relay_ns_stack",sizeof(Word)*(2048-freeNs));
	REQUIRE(freeNs>=512);
	Word unused=0;
	while(unused<4096 && stack_bottom[unused]==0xaabbccdd){ ++unused; }
	report("relay_stack",sizeof(Word)*(4096-unused));
	report("relay_heap",pool.peak*Pool::Unit);
	report("relay_extent",pool.extent*Pool::Unit);
	report("relay_session",sizeof(Session));
	REQUIRE(unused>=512);
	asm volatile("mov r0,#4\n mov r1,%0\n bkpt 0xab"::"r"("OK\n"):"r0","r1","memory");
	finish(0);
}
