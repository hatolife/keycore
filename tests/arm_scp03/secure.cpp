#include "../cmse/exit.hpp"
#include "../arm_common/report.hpp"
#define CHECK(x) do { if(!(x)){ report("failed_check",__LINE__); finish(1); } }while(false)
#define REQUIRE CHECK
#include "../arm_common/pool.hpp"
#include "../element_cmse.hpp"
#include "trace_port.hpp"
#include "../../keycore/platform/rp2350/cmse_assertion.h"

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
constexpr Word Header=SealedBytes+32+24*2;
const auto* const input=_binary_protected_bin_start;
ElementHash digest(Byte flags){
	CHECK(flags==1);
	ElementHash result;
	std::copy_n(input+SealedBytes,result.size(),result.begin());
	return result;
}
[[gnu::noinline]] bool verifyRequest(){
	std::array<Byte,69> message;
	const auto auth=data(); const auto hash=client();
	std::copy(auth.begin(),auth.end(),message.begin());
	std::copy(hash.begin(),hash.end(),message.begin()+auth.size());
	ElementHash actual{};
	return !mbedtls_sha256(message.data(),message.size(),actual.data(),0) && actual==digest();
}
struct SigningPort:Port {
	Control* control=nullptr;
	void powerDown(){
		Port::powerDown();
		if(pulses==2 && trial()==3){ control->enabled=false; }
	}
};
alignas(Provision) Byte area[sizeof(Provision)];
struct Signing {
	Provision& state;
	SigningPort& port;
	Flow<SigningPort>& flow;
	unsigned step=0;
	bool done=false;
	void check(Word result){
		const bool sent=trial()!=4;
		CHECK((trial()==1?result==2:!result) && state.remote.head.revision==3 && !pool.live);
		CHECK(port.offset==(sent?SignBytes:0) && port.pulses==(sent?2u:0u) && flow.random.used==sent);
		CHECK(port.halted && !port.poweredUp && state.control.enabled==(trial()!=3));
		CHECK(std::all_of(pool.heap,pool.heap+sizeof(pool.heap),[](Byte b){ return !b; }));
		Word unused=0;
		while(unused<4096 && stack_bottom[unused]==0xaabbccdd){ ++unused; }
		const Word stack=(4096-unused)*4;
		CHECK(stack && stack<=14336 && pool.peak);
		report("cmse_trial",trial()); report("cmse_stack",stack); report("cmse_heap",pool.peak*Pool::Unit);
		report("cmse_i2c",port.offset);
		done=true;
	}
};
Signing* active=nullptr;
typedef void (*Entry)() __attribute__((cmse_nonsecure_call));
}
namespace keycore { namespace rp2350 {
Word secureBegin(const AssertionPacket& packet){
	CHECK(active);
	return active->flow.gateway.begin(packet);
}
Word securePoll(Word ticket,AssertionReply& reply){
	CHECK(active);
	auto& s=*active;
	if(ticket!=1 || s.done){ return s.flow.gateway.poll(ticket,reply); }
	// ローカル入力と時刻は保護側で模擬する。通常側が送る値を押下や許可に変換しない。
	auto& sample=s.state.policy.sample;
	++s.step;
	sample.now+=trial()==4 && s.step==6?30000:20;
	sample.keys=trial()!=4 && (s.step==3 || s.step==4);
	const auto status=s.flow.gateway.poll(ticket,reply);
	if(s.step<6){
		CHECK(status==1 && !s.flow.random.used && !s.port.pulses && !s.port.offset);
	}else{ s.check(status); }
	return status;
}
} }

extern "C" void test(){
	CHECK(trial()>=1 && trial()<=4);
	CHECK(reinterpret_cast<Word>(_binary_protected_bin_end)-reinterpret_cast<Word>(input)==
		Header+4+2*(GenerateBytes+SignBytes));
	reg(0x50080014)=1;
	installIsolation();
	reg(0xe002ed08)=0x80000000;
	auto& p=*new(area) Provision;
	CHECK(p.start(input) && verifyRequest());
	const auto* generation=input+Header;
	const auto* assertion=generation+2+2*GenerateBytes;
	CHECK(generation[0]+256u*generation[1]==GenerateBytes && assertion[0]+256u*assertion[1]==SignBytes);
	Port create;
	create.limit=GenerateBytes; create.trace=generation+2;
	CHECK(prepare(p,create,input+SealedBytes+32) && create.halted && !create.poweredUp &&
		create.offset==GenerateBytes && create.pulses==2 && !pool.live);
	Ledger ledger(p,2);
	CHECK(ledger.reg.open());
	SigningPort port;
	port.control=&p.control;
	port.limit=SignBytes; port.trace=assertion+2; port.lose=trial()==2;
	Flow<SigningPort> flow(p,ledger.reg,port,input+SealedBytes+32+24);
	Signing instance{p,port,flow};
	asm volatile("dsb\nisb\nmsr msp_ns, %0"::"r"(reg(0x80000000)):"memory");
	CHECK(!keycore_assertion_begin(0x80020000,104) && !keycore_assertion_poll(1,0x80020080,73));
	active=&instance;
	const auto entry=reinterpret_cast<Entry>(reg(0x80000004)&~1u);
	entry();
	finish(104);
}
