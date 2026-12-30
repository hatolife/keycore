#pragma once
#include "../../keycore/platform/rp2350/isolation.hpp"
#include <arm_cmse.h>

// AN505上の試験専用。RP2350の周辺レジスタに書き込まない。
namespace {
using Policy=keycore::rp2350::Isolation;
using Word=Policy::Word;
struct Bank {
	volatile Word& type;
	volatile Word& ctrl;
	volatile Word& rnr;
	volatile Word& rbar;
	volatile Word& rlar;
};
void barrier(){ asm volatile("dsb\nisb":::"memory"); }
void install(Word address,Policy::Map map,bool sau){
	Bank hw{reg(address+(sau?4:0)),reg(address+(sau?0:4)),reg(address+8),reg(address+12),reg(address+16)};
	hw.ctrl=0;
	barrier();
	if(hw.type!=map.type){ finish(sau?111:112); }
	for(unsigned i=0;i<8;++i){
		hw.rnr=i; hw.rbar=map.regions[i].base; hw.rlar=map.regions[i].limit;
	}
	Policy::Map read{};
	if(!sau){
		for(unsigned i=0;i<2;++i){
			auto& mair=reg(address+0x30+4*i);
			mair=map.attributes[i]; read.attributes[i]=mair;
		}
	}
	hw.ctrl=map.control;
	barrier();
	if(!keycore::rp2350::isolation_detail::readMap(&hw,read,map.type) ||
		!Policy::same(read,map) || hw.rnr!=7){ finish(sau?113:114); }
}
void validateRanges(){
	const auto ns=CMSE_NONSECURE|CMSE_MPU_READ;
	const auto write=CMSE_NONSECURE|CMSE_MPU_READWRITE;
	auto access=[](Word p,Word n,int flags){
		return cmse_check_address_range(reinterpret_cast<void*>(p),n,flags)!=nullptr;
	};
	if(!access(Policy::Code,32,ns) || access(Policy::Code,32,write) ||
		!access(Policy::Mailbox,256,write) || !access(Policy::Top-32,32,write) ||
		access(Policy::Mailbox,256,write|CMSE_MPU_UNPRIV) || access(Policy::Code-32,32,ns) ||
		access(Policy::Top,32,ns) || access(Policy::Gate,32,write) ||
		access(Policy::Mailbox-32,64,write) || access(Policy::Top-32,64,ns)){ finish(115); }
}
void installIsolation(){
	// TT系命令は対象メモリを読み書きしない。まずFG16想定アドレスで属性を検査する。
	auto s=Policy::attribution(),n=Policy::memory(false),p=Policy::memory(true);
	install(0xe000edd0,s,true); install(0xe002ed90,n,false);
	validateRanges();
	// AN505の物理RAM位置に対応させてから実際のSG経由の呼出しを行う。
	constexpr Word code=0x80000000,data=0x80020000,top=0x80040000;
	s.regions[0]={code,(top-32u)|1u};
	n.regions[0]=Policy::execute(code,data); n.regions[1]=Policy::data(data,top);
#if defined(KEYCORE_CMSE_VAULT)
	// 保管庫試験用のFlash模擬領域と入力を保護側の実行不可領域に限定する。
	p.regions[1]=Policy::execute(Policy::Flash,0x10080000);
	p.regions[2]=Policy::data(0x10080000,0x100c0000);
	p.regions[4]=Policy::data(0x10100000,0x101a2000);
	p.regions[7]=Policy::execute(Policy::Gate,Policy::Gate+32);
#elif defined(KEYCORE_CMSE_ELEMENT)
	// AN505のSecureバンクに置く作業領域を実行不可とし、SG用の32 Bを別に区切る。
	p.regions[1]=Policy::execute(Policy::Flash,0x10080000);
	p.regions[2]=Policy::data(0x10080000,0x10094000);
	p.regions[7]=Policy::execute(Policy::Gate,Policy::Gate+32);
#else
	p.regions[2]=Policy::data(0x30000000,0x30008000);
#endif
	p.regions[3]=Policy::data(code,top);
	install(0xe000edd0,s,true); install(0xe002ed90,n,false); install(0xe000ed90,p,false);
}
// 試験器のRAM位置に合わせて、保護側16 KiB、通常側8 KiBの下限とMSPを照合する。
void checkStacks(bool boot){
#if defined(KEYCORE_CMSE_VAULT)
	constexpr Word secure=0x100c0000;
#elif defined(KEYCORE_CMSE_ELEMENT)
	constexpr Word secure=0x10094000;
#else
	constexpr Word secure=0x30008000;
#endif
	constexpr Word top=0x80040000,limit=top-(Policy::Top-Policy::NsLimit);
	constexpr Word bottom=secure-(Policy::Code-Policy::SecureLimit);
	if(reg(Policy::Flash)!=secure || reg(0x80000000)!=top || reg(0xe002ed08)!=0x80000000){ finish(116); }
	Word sp,low,control,nsSp,nsLow,nsControl;
	asm volatile("mrs %0,msp":"=r"(sp));
	asm volatile("mrs %0,msplim":"=r"(low));
	asm volatile("mrs %0,control":"=r"(control));
	asm volatile("mrs %0,msp_ns":"=r"(nsSp));
	asm volatile("mrs %0,msplim_ns":"=r"(nsLow));
	asm volatile("mrs %0,control_ns":"=r"(nsControl));
	if(nsSp!=top || nsLow!=limit){ finish(117); }
	if(sp>secure || (sp&7) || low!=bottom || sp<bottom+Policy::HandoffReserve){ finish(118); }
	// 初回は両CONTROLが0。試験用の暗号処理後は浮動小数点の使用履歴を区別する。
	if(boot?(control || nsControl):((control&~12u) || (nsControl&~4u))){ finish(119); }
}
void prepareStacks(){
	constexpr Word top=0x80040000,limit=top-(Policy::Top-Policy::NsLimit);
	asm volatile("dsb\n msr msp_ns,%0\n msr msplim_ns,%1\n isb"::"r"(top),"r"(limit):"memory");
	checkStacks(true);
}
}
#if defined(KEYCORE_CMSE_ELEMENT) || defined(KEYCORE_CMSE_VAULT)
// 浮動小数点レジスタを使うテスト本体へ入る前に呼ぶ。
extern "C" void setup_isolation(){
	reg(0x50080014)=1;
	installIsolation();
	reg(0xe002ed08)=0x80000000;
	prepareStacks();
}
#endif
