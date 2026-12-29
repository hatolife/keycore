#pragma once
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
#define REQUIRE(x) do { if(!(x)){ finish(__LINE__); } }while(false)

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
void startKeys(DeviceKeys& d){
	TestSource source;
	DeviceBoot boot;
	boot.isolation=Isolation::Result::Match;
	boot.floor={23,72};
	boot.running={{{1}},108,23,0};
	boot.record.current=boot.verified[0]=boot.running;
	DeviceEnrollment e{{{1}},{{2}},1,{{10,0,200,138,70,56,202,152,70,206,75,222,58,145,98,96,51,73,197,10,116,202,252,25,86,58,247,185,178,241,33,29}}};
	REQUIRE(d.start(boot,e,source) && source.denied);
}
}
