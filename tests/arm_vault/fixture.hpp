#pragma once
#include "../../keycore/platform/rp2350/large_vault.hpp"
#include "../../keycore/auth/secret/manager_credential.hpp"
#ifndef KEYCORE_VAULT_RELAY_HOST
#include "../cmse/exit.hpp"
#include "../arm_common/report.hpp"
#endif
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
#ifndef KEYCORE_VAULT_RELAY_HOST
#define REQUIRE(x) do { if(!(x)){ finish(__LINE__); } }while(false)
#endif

// AN505のRAMで専用Flashを模擬する。実デバイスの消去・書込みは行わない。
__attribute__((section(".flash"))) Byte memory[148*Sector];
template<unsigned Count,Byte* Storage> struct TestFlash {
	bool read(unsigned s,unsigned p,Byte* out,std::size_t n){
		REQUIRE(s<Count && n==Page && p%Page==0 && p<Sector);
		std::copy_n(Storage+s*Sector+p,n,out);
		return true;
	}
	bool program(unsigned s,unsigned p,const Byte* in,std::size_t n){
		REQUIRE(s<Count && n==Page && p%Page==0 && p<Sector);
		auto* out=Storage+s*Sector+p;
		for(unsigned i=0;i<n;++i){ REQUIRE(out[i]==255); out[i]=in[i]; }
		return true;
	}
	bool erase(unsigned s){ REQUIRE(s<Count); std::fill_n(Storage+s*Sector,Sector,255); return true; }
};
using Flash=TestFlash<148,memory>;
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
	boot.device=e.device;
	REQUIRE(d.start(boot,e,source) && source.denied);
}
}
