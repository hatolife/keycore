#include "../cmse/exit.hpp"
#include "../arm_common/report.hpp"
#define CHECK(x) do { if(!(x)){ report("failed_check",__LINE__); finish(1); } }while(false)
#define REQUIRE CHECK
#include "../arm_common/pool.hpp"
#include "../element_change_steps.hpp"

extern "C" const std::uint8_t _binary_fixture_bin_start[],_binary_fixture_bin_end[];
extern "C" volatile std::uint32_t stack_bottom[4096];
namespace {
Pool pool;
Word deny=0,allocs=0,beforeHandshake=0;
extern "C" void* __wrap_calloc(std::size_t count,std::size_t n){
	if(++allocs==deny){ return nullptr; }
	return pool.alloc(count,n);
}
extern "C" void __wrap_free(void* p){ if(p){ pool.release(p); } }

constexpr std::size_t ClockCount=1668,RotationCount=1532;
constexpr std::size_t Header=SealedBytes+24+32;
constexpr std::size_t FixtureBytes=Header+2*ClockCount+Se050Registration{}.image.bytes.size()+3*(24+2)+2*RotationCount;
const auto* const fixture=_binary_fixture_bin_start;

ElementHash digest(Byte flags){
	CHECK(flags==1);
	ElementHash expected;
	std::copy_n(fixture+SealedBytes+24,expected.size(),expected.begin());
	return expected;
}
// ホストの一時鍵で生成した1回分の応答だけを返す。全出力バイトと転送方向を照合する。
struct Port {
	Word now=0xffff0000,offset=0,pulses=0,limit=ClockCount;
	const Byte* trace=fixture+Header;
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
		CHECK(!halted && !ready && !done && offset<limit);
		const auto* next=trace+offset*2;
		CHECK(next[0]==(input?1:0));
		if(input){
			value=next[1];
			if(lose && offset==limit-1){ value^=1; }
			ready=true;
		}else{ CHECK(data==next[1]); }
		++offset; done=last;
	}
};

bool evaluate(bool lose,Word failAt,ElementChannel* saved=nullptr){
	allocs=deny=0;
	Control control; DeviceKeys keys;
	CHECK(startDevice(fixture,keys,control) && !pool.live);
	const auto bootCalls=allocs;
	deny=failAt?bootCalls+failAt:0;
	bool fresh=true;
	auto rng=[&](Byte* out,std::size_t n){
		CHECK(fresh && n==24); fresh=false;
		if(!failAt){ beforeHandshake=allocs-bootCalls; }
		std::copy_n(fixture+SealedBytes,n,out);
		return true;
	};
	Port port; Authority authority;
	port.lose=lose;
	Se050T1Element<Port> access(port);
	const bool ok=useRegistered(keys,control,control.registration,fixture,access,authority,rng,saved);
	CHECK(port.halted && !port.poweredUp && !pool.live);
	if(fresh){ CHECK(failAt && !port.pulses && !port.offset); }
	else{ CHECK(port.pulses==2); }
	CHECK(std::all_of(pool.heap,pool.heap+sizeof(pool.heap),[](Byte b){ return !b; }));
	if(!failAt){ CHECK(port.offset==ClockCount); }
	return ok;
}
[[gnu::noinline]] Word rotate(ElementChannel& remote){
	Control control; DeviceKeys keys;
	CHECK(startDevice(fixture,keys,control) && !pool.live);
	auto next=successor();
	const auto* cursor=fixture+Header+ClockCount*2;
	const auto* const end=fixture+FixtureBytes;
	CHECK(static_cast<std::size_t>(end-cursor)>=next.image.bytes.size());
	std::copy_n(cursor,next.image.bytes.size(),next.image.bytes.begin());
	cursor+=next.image.bytes.size();
	Word total=0;
	for(unsigned i=0;i<4;++i){
		Port port;
		port.limit=0;
		const auto* random=cursor;
		if(i){
			CHECK(end-cursor>=26);
			port.limit=cursor[24]+(Word(cursor[25])<<8);
			cursor+=26;
			CHECK(port.limit && port.limit<1000 && static_cast<Word>(end-cursor)>=2*port.limit);
			port.trace=cursor;
			cursor+=2*port.limit;
		}
		unsigned calls=0;
		auto rng=[&](Byte* out,std::size_t n){
			CHECK(i && !calls++ && n==24);
			std::copy_n(random,n,out); return true;
		};
		CHECK(changeStep(i,keys,remote,fixture,control.registration,next,port,rng));
		CHECK(port.offset==port.limit && port.halted && !port.poweredUp && !pool.live && calls==(i?1u:0u));
		CHECK(std::all_of(pool.heap,pool.heap+sizeof(pool.heap),[](Byte b){ return !b; }));
		total+=port.offset;
	}
	CHECK(end==cursor && total==RotationCount && remote.head.revision==8);
	return total;
}
}

extern "C" void test(){
	CHECK(reinterpret_cast<std::uintptr_t>(_binary_fixture_bin_end)-reinterpret_cast<std::uintptr_t>(fixture)==FixtureBytes);
	CHECK(evaluate(false,0));
	const Word successCalls=allocs;
	CHECK(successCalls>20 && pool.allocations==successCalls);
	CHECK(!evaluate(true,0));
	// 個体鍵の起動後、登録画像の復元・認証開始時の動的割当失敗後に解放を確認する。
	CHECK(beforeHandshake>16 && beforeHandshake+16<successCalls);
	for(unsigned i=1;i<=16;++i){
		CHECK(!evaluate(false,i));
		CHECK(!evaluate(false,beforeHandshake+i));
	}
	ElementChannel remote;
	CHECK(evaluate(false,0,&remote));
	const auto prior=allocs;
	const auto changeBytes=rotate(remote);
	report("rotation_bytes",changeBytes);
	report("rotation_calls",allocs-prior);
	Word untouched=0;
	while(untouched<4096 && stack_bottom[untouched]==0xaabbccdd){ ++untouched; }
	const Word stack=(4096-untouched)*sizeof(Word);
	report("i2c_bytes",ClockCount);
	report("stack_bytes",stack);
	report("session_bytes",sizeof(Se050AesSession));
	report("registry_bytes",sizeof(Registry));
	report("pool_peak_bytes",pool.peak*Pool::Unit);
	report("pool_extent_bytes",pool.extent*Pool::Unit);
	report("allocation_calls",successCalls);
	CHECK(stack>0 && stack<=14*1024 && !pool.live && pool.peak);
	finish(0);
}
