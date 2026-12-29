#include "../cmse/exit.hpp"
#include "../arm_common/report.hpp"
#define CHECK(x) do { if(!(x)){ report("failed_check",__LINE__); finish(1); } }while(false)
#define REQUIRE CHECK
#include "../arm_common/pool.hpp"
#include "../se050_steps.hpp"

extern "C" const std::uint8_t _binary_fixture_bin_start[],_binary_fixture_bin_end[];
extern "C" volatile std::uint32_t stack_bottom[4096];
namespace {
Pool pool;
Word deny=0,allocs=0;
extern "C" void* __wrap_calloc(std::size_t count,std::size_t n){
	if(++allocs==deny){ return nullptr; }
	return pool.alloc(count,n);
}
extern "C" void __wrap_free(void* p){ if(p){ pool.release(p); } }

constexpr std::size_t ClockCount=1668;
constexpr std::size_t Header=16+8+32;
const auto* const fixture=_binary_fixture_bin_start;

ElementHash digest(Byte flags){
	CHECK(flags==1);
	ElementHash expected;
	std::copy_n(fixture+24,expected.size(),expected.begin());
	return expected;
}
struct Source {
	bool fresh=true;
	bool active(const Se050Profile& p) const{
		return p.identity==profile().identity && p.session==profile().session && p.version==profile().version;
	}
	bool acquire(const Se050Profile& p,SecretBuffer<16>& key,SecretBuffer<8>& challenge){
		if(!active(p) || !fresh){ return false; }
		fresh=false;
		std::copy_n(fixture,16,key.data());
		std::copy_n(fixture+16,8,challenge.data());
		return true;
	}
};

// ホストの一時鍵で生成した1回分の応答だけを返す。全出力バイトと転送方向を照合する。
struct Port {
	Word now=0xffff0000,offset=0,pulses=0;
	bool halted=true,poweredUp=false,ready=false,done=false,lose=false;
	Byte value=0;
	bool owner() const{ return true; }
	Word us(){ return now+=10; }
	void isolate(){ halted=true; done=false; ready=false; }
	void powerDown(){ poweredUp=false; ++pulses; }
	void releaseEnable(){ poweredUp=true; }
	bool powered() const{ return poweredUp; }
	bool linesHigh() const{ return true; }
	void releaseReset(){ halted=false; }
	bool resetDone() const{ return true; }
	bool configure(){ return true; }
	bool active() const{ return !halted; }
	bool configured() const{ return !halted; }
	bool fault() const{ return false; }
	bool stopped() const{ return done; }
	bool idle() const{ return true; }
	bool available() const{ return ready; }
	bool writable() const{ return !halted; }
	Byte read(){ CHECK(ready); ready=false; return value; }
	void acknowledgeStop(){ CHECK(done); done=false; }
	void command(bool input,Byte data,bool last){
		CHECK(!halted && !ready && !done && offset<ClockCount);
		const auto* next=fixture+Header+offset*2;
		CHECK(next[0]==(input?1:0));
		if(input){
			value=next[1];
			if(lose && offset==ClockCount-1){ value^=1; }
			ready=true;
		}else{ CHECK(data==next[1]); }
		++offset; done=last;
	}
};

bool evaluate(bool lose,Word failAt){
	allocs=0; deny=failAt;
	Source source; Port port; Authority authority;
	port.lose=lose;
	Se050T1Element<Port> access(port);
	const bool ok=access.evaluate(profile(),source,[&](auto& driver){ return exercise(driver,authority); });
	CHECK(port.halted && !port.poweredUp && port.pulses==2 && !source.fresh && !pool.live);
	CHECK(std::all_of(pool.heap,pool.heap+sizeof(pool.heap),[](Byte b){ return !b; }));
	if(!failAt){ CHECK(port.offset==ClockCount); }
	return ok;
}
}

extern "C" void test(){
	CHECK(reinterpret_cast<std::uintptr_t>(_binary_fixture_bin_end)-reinterpret_cast<std::uintptr_t>(fixture)==Header+ClockCount*2);
	CHECK(evaluate(false,0));
	const Word successCalls=allocs;
	CHECK(successCalls>20 && pool.allocations==successCalls);
	CHECK(!evaluate(true,0));
	// セッション確立時のCMACと、個体照合時の動的割当失敗後に解放を確認する。
	for(unsigned i=1;i<=16;++i){ CHECK(!evaluate(false,i)); }
	CHECK(evaluate(false,0));
	Word untouched=0;
	while(untouched<4096 && stack_bottom[untouched]==0xaabbccdd){ ++untouched; }
	const Word stack=(4096-untouched)*sizeof(Word);
	report("i2c_bytes",ClockCount);
	report("stack_bytes",stack);
	report("session_bytes",sizeof(Se050AesSession));
	report("pool_peak_bytes",pool.peak*Pool::Unit);
	report("pool_extent_bytes",pool.extent*Pool::Unit);
	report("allocation_calls",successCalls);
	CHECK(stack>0 && stack<=14*1024 && !pool.live && pool.peak);
	finish(0);
}
