#include "../../keycore/platform/rp2350/large_vault.hpp"
#include "../../keycore/auth/secret/manager_credential.hpp"
#include "../cmse/exit.hpp"
#include <new>

namespace {
using namespace keycore;
using namespace keycore::rp2350;
using Byte=std::uint8_t;
using Word=std::uint32_t;
using Key=SecretBuffer<32>;
using S=VaultStatus;
using H=VaultHistory;
constexpr Word Page=256,Sector=4096;
void hardFault(){ finish(101); }
#define REQUIRE(x) do { if(!(x)){ finish(__LINE__); } }while(false)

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

// ホストへの通知は固定の項目名と使用量だけに限定する。
void report(const char* label,Word value){
	char buf[60]{};
	auto* out=buf;
	while(*label){ *out++=*label++; }
	*out++='=';
	Word div=1000000000;
	while(div>1 && div>value){ div/=10; }
	do { *out++=static_cast<char>('0'+value/div); value%=div; div/=10; }while(div);
	*out++='\n';
	asm volatile("mov r0,#4\n mov r1,%0\n bkpt 0xab"::"r"(buf):"r0","r1","memory");
}
// AN505のRAMで専用Flashを模擬する。実デバイスの消去・書込みは行わない。
__attribute__((section(".flash"))) Byte memory[148*Sector];
struct Flash {
	bool read(unsigned s,unsigned p,Byte* out,std::size_t n){
		REQUIRE(s<148 && n==Page && p%Page==0 && p<Sector);
		std::copy_n(memory+s*Sector+p,n,out);
		return true;
	}
	bool program(unsigned s,unsigned p,const Byte* in,std::size_t n){
		REQUIRE(s<148 && n==Page && p%Page==0 && p<Sector);
		auto* out=memory+s*Sector+p;
		for(unsigned i=0;i<n;++i){ REQUIRE(out[i]==255); out[i]=in[i]; }
		return true;
	}
	bool erase(unsigned s){ REQUIRE(s<148); std::fill_n(memory+s*Sector,Sector,255); return true; }
};
struct Remote {
	OwnerAnchor head{};
	bool read(const AnchorRequest& r,AnchorReceipt& out){
		out={r,head.revision?AnchorState::Active:AnchorState::Virgin,AnchorStatus::Read,head,10000-head.revision};
		return true;
	}
	template<class Guard> bool replace(const AnchorRequest& r,Guard allow,AnchorReceipt& out){
		if(!(r.before==head) || !allow()){ return false; }
		head=r.after;
		out={r,AnchorState::Active,AnchorStatus::Saved,head,10000-head.revision};
		return true;
	}
};
struct Permit {
	unsigned id;
	Word generation;
	bool used=false;
	bool operator()() const{ return true; }
	bool bound(const AnchorId& vault,Word g,unsigned i) const{ return vault[0]==3 && generation==g && id==i && !used; }
	bool consume(const AnchorId& vault,Word g,unsigned i){ if(!bound(vault,g,i)){ return false; } used=true; return true; }
};
// 既知の試験用入力。個体秘密や暗号乱数として使用しない。
struct TestSource {
	bool denied=false;
	bool inspect(RootPage& out){ out={16,0,0x3d3d3d,denied?15u:13u,0,0,true}; return true; }
	bool readPair(unsigned row,Byte* out){ for(unsigned i=0;i<4;++i){ out[i]=2*row+i; } return !denied; }
	bool denyUntilReset(){ denied=true; return true; }
};
struct TestSequence {
	Word seq=17;
	bool operator()(Byte* data,std::size_t n){
		for(std::size_t i=0;i<n;++i){ seq=1664525u*seq+1013904223u; data[i]=seq>>24; }
		return true;
	}
};
using Anchor=IndependentAnchor<Remote>;
using Vault=LargeVault<Flash,Anchor,TestSequence>;
alignas(Vault) Byte workspace[sizeof(Vault)];
static_assert(sizeof(Vault)<=12*1024,"vault memory budget");

void testKeys(DeviceKeys& d,TestSequence& rng,Key& dek){
	TestSource source;
	DeviceBoot boot;
	boot.isolation=Isolation::Result::Match;
	boot.floor={23,72};
	boot.running={{{1}},108,23,0};
	boot.record.current=boot.verified[0]=boot.running;
	DeviceEnrollment e{{{1}},{{2}},1,{{10,0,200,138,70,56,202,152,70,206,75,222,58,145,98,96,51,73,197,10,116,202,252,25,86,58,247,185,178,241,33,29}}};
	REQUIRE(d.start(boot,e,source) && source.denied);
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
