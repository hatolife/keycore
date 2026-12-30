#include "../cmse/exit.hpp"
#include "../arm_common/report.hpp"
#define CHECK(x) do { if(!(x)){ report("failed_check",__LINE__); finish(1); } }while(false)
#define REQUIRE CHECK
#include "../arm_common/pool.hpp"
#include "../firmware_staging.hpp"
#ifdef KEYCORE_TEST_ROLLBACK
#include "../signed_rollback.hpp"
extern "C" const std::uint8_t _binary_boot_bin_start[],_binary_boot_bin_end[];
#endif

extern "C" const std::uint8_t _binary_fixture_bin_start[],_binary_fixture_bin_end[];
extern "C" volatile std::uint32_t stack_bottom[4096];
namespace {
__attribute__((section(".flash"))) Byte bytes[Staging::Capacity];
Pool pool;
Word deny=0,allocs=0;
extern "C" void* __wrap_calloc(std::size_t count,std::size_t n){
	if(++allocs==deny){ return nullptr; }
	return pool.alloc(count,n);
}
extern "C" void __wrap_free(void* p){ if(p){ pool.release(p); } }
void released(){
	CHECK(!pool.live && std::all_of(pool.heap,pool.heap+sizeof(pool.heap),[](Byte b){ return !b; }));
}
}

void testBoot(const keycore::rp2350::VerifiedRelease&);
extern "C" void test(){
	const auto* fixture=_binary_fixture_bin_start;
	const auto length=reinterpret_cast<std::uintptr_t>(_binary_fixture_bin_end)-reinterpret_cast<std::uintptr_t>(fixture);
#ifdef KEYCORE_TEST_ROLLBACK
	const rollback_test::Bundle test(fixture,length,static_cast<Pico2Role>(KEYCORE_UPDATE_ROLE));
	CHECK(test.device.board==KEYCORE_UPDATE_BOARD);
	CHECK(reinterpret_cast<Word>(_binary_boot_bin_end)-reinterpret_cast<Word>(_binary_boot_bin_start)==32);
	boot_test::TestKey key;
	std::copy_n(_binary_boot_bin_start,key.size(),key.begin());
	rollback_test::exercise(test,key,bytes);
	mbedtls_platform_zeroize(key.data(),key.size());
	released();
	report("rollback_mock_bytes",test.next.size);
#else
	constexpr Word Prefix=192+2*ReleaseManifest::Size;
	CHECK(length>Prefix+4096 && length<=Prefix+Staging::Capacity);
	ReleaseAuthority issuer;
	std::copy_n(fixture,64,issuer.point.begin());
	issuer.generation=4; issuer.acceptedSequence=37; issuer.enabled=true;
	Pico2Target target{KEYCORE_UPDATE_BOARD,static_cast<Pico2Role>(KEYCORE_UPDATE_ROLE),0x90010,{},3,0};
	std::copy_n(fixture+64,32,target.keys[0].begin());
	std::copy_n(fixture+96,32,target.keys[1].begin());
	VerifiedRelease approved{{{},0x90011,2},{},4,38};
	std::copy_n(fixture+128,32,approved.statement.begin());
	std::copy_n(fixture+160,32,approved.firmware.image.begin());
	const auto* packet=fixture+192;
	Transfer tx(bytes,fixture+Prefix,length-Prefix,target,issuer);
	CHECK(tx.receive(packet,approved));
	released();
	const Word successCalls=allocs;
	CHECK(successCalls>20 && pool.allocations==successCalls);
	const auto steps=tx.operations;
	const auto* alternate=packet+ReleaseManifest::Size;
	tx.reset();
	CHECK(!tx.receive(alternate,approved) && !tx.operations);
	tx.reset(); tx.target.role=otherRole(target.role);
	CHECK(!tx.receive(alternate,approved) && tx.operations==steps && tx.observations==2);
	tx.target=target;
	released();
	for(auto error:{Failure::Flip,Failure::Revoke,Failure::Tail,Failure::Final}){
		tx.reset(); tx.fail=error;
		CHECK(!tx.receive(packet,approved));
		released();
	}
	tx.reset(); tx.cut=257;
	CHECK(!tx.receive(packet,approved) && tx.operations==257);
	released();
	// 目録の検証開始時のメモリ不足は消去前に検出する。
	for(unsigned i=1;i<=16;++i){
		tx.reset(); allocs=0; deny=i;
		CHECK(!tx.receive(packet,approved) && !tx.operations);
		released();
	}
	tx.reset(); allocs=deny=0;
	CHECK(tx.receive(packet,approved));
	released();
	testBoot(approved);
	released();
	report("signed_image_bytes",tx.size);
	report("operations",tx.operations);
	report("allocation_calls",successCalls);
#endif
	Word untouched=0;
	while(untouched<4096 && stack_bottom[untouched]==0xaabbccdd){ ++untouched; }
	const Word stack=(4096-untouched)*sizeof(Word);
	report("stack_bytes",stack);
	report("pool_peak_bytes",pool.peak*Pool::Unit);
	report("pool_extent_bytes",pool.extent*Pool::Unit);
	CHECK(stack>0 && stack<=14*1024 && pool.peak);
	finish(0);
}
