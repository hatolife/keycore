#include "fixture.hpp"

namespace {
void hardFault(){ finish(101); }
// 試験用の固定長プール。割当の上限を超えたら動作を停止する。
constexpr Word Unit=32,Units=96;
alignas(8) Byte heap[Units*Unit];
std::uint16_t taken[Units];
Word live=0,peak=0,allocations=0,failAt=0;
extern "C" void* __wrap_calloc(std::size_t count,std::size_t n){
	if(++allocations==failAt || !n || !count || n>sizeof(heap)/count){ return nullptr; }
	const Word units=(n*count+Unit-1)/Unit;
	for(Word i=0;i+units<=Units;){
		if(taken[i]){ i+=taken[i]; continue; }
		Word end=i;
		while(end<i+units && !taken[end]){ ++end; }
		if(end!=i+units){ i=end; continue; }
		taken[i]=units;
		live+=units;
		peak=std::max(peak,live);
		auto* bytes=heap+i*Unit;
		std::fill_n(bytes,units*Unit,0);
		return bytes;
	}
	return nullptr;
}
extern "C" void __wrap_free(void* p){
	if(!p){ return; }
	auto* bytes=static_cast<Byte*>(p);
	REQUIRE(bytes>=heap && bytes<heap+sizeof(heap) && (bytes-heap)%Unit==0);
	const Word slot=(bytes-heap)/Unit;
	REQUIRE(taken[slot] && live>=taken[slot]);
	mbedtls_platform_zeroize(bytes,taken[slot]*Unit);
	live-=taken[slot];
	taken[slot]=0;
}

using Anchor=IndependentAnchor<Remote>;
using Vault=LargeVault<Flash,Anchor,TestSequence>;
alignas(Vault) Byte workspace[sizeof(Vault)];
static_assert(sizeof(Vault)<=12*1024,"vault memory budget");

void testKeys(DeviceKeys& d,TestSequence& rng,Key& dek){
	startKeys(d);
	Key factor,password,unwrapped;
	REQUIRE(rng(password.data(),32) && rng(dek.data(),32));
	ManagerCredential c;
	REQUIRE(createManagerCredential(c,1,ManagerKdfMin,password.data(),32,rng,&factor));
	VaultBinding bind{{{3}},1,VaultUnlock::Owner};
	WrappedVaultKey wrap;
	REQUIRE(d.wrap(wrap,bind,factor,dek,rng));
	factor.clear();
	REQUIRE(verifyManagerCredential(c,1,password.data(),32,&factor)==ManagerVerifyResult::Match);
	REQUIRE(d.unwrap(unwrapped,wrap,bind,factor) && !mbedtls_ct_memcmp(dek.data(),unwrapped.data(),32));
	REQUIRE(!live);
}
void exercise(){
	TestSequence rng;
	DeviceKeys d;
	Key dek;
	testKeys(d,rng,dek);
	report("PBKDF2_iterations_each",ManagerKdfMin);
	AnchorScope scope{{{1}},{{2}},1,1,AnchorPurpose::Vault};
	Flash flash;
	Remote service;
	Anchor a(service,scope,{{4}});
	Vault& v=*new(workspace) Vault(flash,a,rng,d,{{3}},scope);
	auto guard=[](){ return true; };
	REQUIRE(v.initialize(dek,guard)==S::Ok);
	Byte marker=1;
	const vault_directory::Format::Records fields{{{1,&marker,1},{2},{3,&marker,1},{4}}};
	for(unsigned i=1;i<=Vault::capacity();++i){
		marker=i;
		REQUIRE(v.put(i,i,fields,H::Discard,dek,guard)==S::Ok && !live);
	}
	marker=217;
	REQUIRE(v.put(193,1,fields,H::Retain,dek,guard)==S::Ok);
	REQUIRE(v.restore(194,1,dek,guard)==S::Ok);
	REQUIRE(v.purge(195,1,dek,guard)==S::Ok);
	Word generation=0;
	failAt=allocations+1;
	REQUIRE(v.version(generation,dek,guard)==S::Failed && !generation && !live);
	// ログMACの割当失敗で同じインスタンスは停止する。再開は新規の認証済み読取り後。
	REQUIRE(v.version(generation,dek,guard)==S::Failed && !generation && !live);
	v.~Vault();
	Anchor next(service,scope,{{5}});
	Vault& checked=*new(workspace) Vault(flash,next,rng,d,{{3}},scope);
	REQUIRE(checked.version(generation,dek,guard)==S::Ok && generation==195);
	for(unsigned i=1;i<=Vault::capacity();++i){
		Permit permit{i,generation};
		REQUIRE(checked.use(generation,i,dek,permit,[&](const Byte* p,std::size_t n){ return n==1 && p[0]==i; })==S::Ok);
		REQUIRE(!live && permit.used);
	}
	checked.~Vault();
	report("vault_bytes",sizeof(Vault));
	report("items",Vault::capacity());
}
}
extern "C" volatile Word stack_bottom[2048],stack_top[];
extern "C" void runTest(){
	exercise();
	Word untouched=0;
	while(untouched<2048 && stack_bottom[untouched]==0xaabbccdd){ ++untouched; }
	const Word stack=(2048-untouched)*sizeof(Word);
	report("stack_bytes",stack);
	report("pool_peak_bytes",peak*Unit);
	report("allocation_calls",allocations);
	REQUIRE(stack>0 && stack<=7168 && !live && peak);
	finish(0);
}
extern "C" __attribute__((naked)) void reset(){
	asm volatile(
		"ldr r0,=0xe000ed88\n ldr r1,=0x00f00000\n str r1,[r0]\n dsb\n isb\n"
		"ldr r0,=stack_bottom\n msr msplim,r0\n ldr r1,=stack_top\n ldr r2,=0xaabbccdd\n"
		"1: str r2,[r0],#4\n cmp r0,r1\n blo 1b\n b runTest");
}
extern "C" __attribute__((section(".vectors"),used)) const std::uintptr_t vectors[]={
	(std::uintptr_t)stack_top,(std::uintptr_t)reset,(std::uintptr_t)hardFault,(std::uintptr_t)hardFault,
	(std::uintptr_t)hardFault,(std::uintptr_t)hardFault,(std::uintptr_t)hardFault,(std::uintptr_t)hardFault};
