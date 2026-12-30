#include "../../keycore/platform/rp2350/assertion_gateway.hpp"
#include "../../keycore/platform/rp2350/cmse_assertion.h"
#include "../../keycore/platform/rp2350/cmse_access.hpp"
#include "exit.hpp"

namespace {
using namespace keycore;
using namespace keycore::rp2350;
void error(){ finish(100); }
struct Registry {
	ElementHandle registered{};
	Registry(){
		auto& k=registered.key;
		k.identity.chip[0]=1; k.identity.board[0]=2; k.identity.principal=3; k.identity.epoch=1;
		k.credential[0]=4; k.rp[0]=5; k.generation=1; k.object=6; k.purpose=ElementPurpose::FidoEs256;
		registered.point[0]=4;
	}
	bool find(const ElementHash& credential,ElementHandle& out){
		if(credential!=registered.key.credential){ return false; }
		out=registered; return true;
	}
};
struct Authority {
	// 固定の試験要求のみ。独立カウンターは0129の結合試験で扱う。
	template<class Check,class Sign> bool assertion(const ElementRequest&,Check,Sign sign){ return sign(); }
	Registry& registry;
	std::uint32_t sample=0;
	ElementInput input(){
		// Secure側が供給する試験用の解除・押下・解放。実GPIOは扱わない。
		const auto n=sample++;
		return {n*20,1,(n==3 || n==4)?1u:0u,true,false};
	}
	bool allows(const ElementRequest& r){
		const ElementHash digest{{0x7f,0xe6,0xea,0x62,0x7a,0x86,0x51,0x5a,0x96,0x6e,0x8a,0x81,0xab,0x16,0x72,0xa5,0x2e,0x0b,0x48,0xee,0xbc,0x4f,0xbb,0xfa,0x11,0xbe,0x01,0xa9,0xb6,0x98,0x3a,0x50}};
		const bool authorized=r.operation==ElementOperation::Assert && !r.userVerified &&
			r.handle==registry.registered && r.digest==digest && r.usbGeneration==1;
		if(!authorized){ sample=0; }
		return authorized;
	}
};
struct FakeChip {
	template<class G> bool generate(const ElementKey&,G,ElementPoint&){ return false; }
	template<class G> bool erase(const ElementHandle&,G){ return false; }
	template<class G> bool sign(const ElementHandle&,const ElementHash&,G guard,ElementSignature& out){
		if(!guard()){ return false; }
		// 実署名と区別できる試験マーカーだけを返す。
		out.size=1; out.der[0]=0xa5; return true;
	}
};
using Service=FidoElement<FakeChip,Authority>;
using Gateway=AssertionGateway<Service,Registry>;
Gateway* gateway=nullptr;
bool callable=false;
typedef void (*Entry)() __attribute__((cmse_nonsecure_call));
volatile std::uint32_t& reg(std::uint32_t address){ return *reinterpret_cast<volatile std::uint32_t*>(address); }
}
namespace keycore { namespace rp2350 {
std::uint32_t secureBegin(const AssertionPacket& packet){ if(!callable){ finish(103); } return gateway->begin(packet); }
std::uint32_t securePoll(std::uint32_t ticket,AssertionReply& reply){ if(!callable){ finish(104); } return gateway->poll(ticket,reply); }
} }
#ifdef KEYCORE_CMSE_LAYOUT
#include "isolation.hpp"
extern "C" __attribute__((naked)) void reset_secure(){
	asm volatile("ldr r0,=0x30004000\n msr msplim,r0\n isb\n b start_secure");
}
#endif
extern "C" void start_secure(){
	// 0120のMbed TLSはsoftfpで生成される。Secure側だけでFP命令を許可する。
	reg(0xe000ed88)=0x00f00000;
	asm volatile("dsb\nisb":::"memory");
	Registry registry;
	Authority authority{registry};
	FakeChip chip;
	Service service{chip,authority,{PresenceMode::Key,1,0},1};
	Gateway instance{service,registry};
	gateway=&instance;
	// AN505専用。SAUで試験用NS領域と32 BのNSC領域だけを設定する。
	reg(0x50080014)=1;
#ifdef KEYCORE_CMSE_LAYOUT
	installIsolation();
#else
	reg(0xe000edd8)=0;
	reg(0xe000eddc)=0x80000000; reg(0xe000ede0)=0x8001ffe1;
	reg(0xe000edd8)=1;
	reg(0xe000eddc)=0x10010000; reg(0xe000ede0)=0x10010003;
#ifdef KEYCORE_CMSE_SPLIT
	reg(0xe000edd8)=0; reg(0xe000ede0)=0x80010021;
	// 共有スロットを複数のSAU領域にまたがらせる。先頭だけの検査では検出できない。
	reg(0xe000edd8)=2;
	reg(0xe000eddc)=0x80010040; reg(0xe000ede0)=0x800100a1;
	reg(0xe000edd8)=3;
	reg(0xe000eddc)=0x800100c0; reg(0xe000ede0)=0x8001ffe1;
#endif
	reg(0xe000edd0)=1;
#endif
	reg(0xe002ed08)=0x80000000;
#ifdef KEYCORE_CMSE_READONLY
	// NSの特権コードにも応答範囲の書込みを許可しない。引渡し前に試験値を入れる。
	for(unsigned i=0;i<73;++i){ reinterpret_cast<volatile std::uint8_t*>(0x80010080)[i]=0x5a; }
	reg(0xe002edc0)=0x44;
	reg(0xe002ed98)=0;
	reg(0xe002ed9c)=0x80010087;
	reg(0xe002eda0)=0x800100c1;
	reg(0xe002ed94)=5;
#endif
#ifdef KEYCORE_CMSE_LAYOUT
	prepareStacks();
#else
	asm volatile("dsb\nisb\nmsr msp_ns, %0"::"r"(reg(0x80000000)):"memory");
#endif
	if(keycore_assertion_begin(0x80010000,104) || keycore_assertion_poll(1,0x80010080,73)){ finish(101); }
#ifndef KEYCORE_CMSE_DENY
	callable=true;
#endif
	const auto entry=reinterpret_cast<Entry>(reg(0x80000004)&~1u);
	cmse_access::Window grant(cmse_access::Service::Fido);
	if(!grant){ finish(105); }
	entry();
	finish(102);
}
extern "C" __attribute__((section(".vectors"),used)) const std::uintptr_t vectors[]={
	0x30008000,
#ifdef KEYCORE_CMSE_LAYOUT
	(std::uintptr_t)reset_secure,
#else
	(std::uintptr_t)start_secure,
#endif
	(std::uintptr_t)error,(std::uintptr_t)error,
	(std::uintptr_t)error,(std::uintptr_t)error,(std::uintptr_t)error,(std::uintptr_t)error};
