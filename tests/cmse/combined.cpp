// 0134。鍵や外部通信を使わず、実際の4入口と固定の試験応答で境界だけを結合する。
#include "exit.hpp"
#include "../../keycore/platform/rp2350/cmse_assertion.h"
#include "../../keycore/platform/rp2350/cmse_credential.h"
#include "../../keycore/platform/rp2350/cmse_tls.h"
extern "C" const std::uint8_t __trial[];
namespace {
using Word=std::uint32_t;
using Byte=std::uint8_t;
constexpr Word Base=0x80020000,End=Base+0x1100;
constexpr Word Stamp=0x4b435354,Token=0x12345;
Word trial(){ return reinterpret_cast<Word>(__trial); }
void error(){ finish(100); }
}

#if __ARM_FEATURE_CMSE & 2
#include "../../keycore/platform/rp2350/cmse_access.hpp"
#include "../../keycore/platform/rp2350/assertion_gateway.hpp"
#include "../../keycore/auth/element/credential_reply.hpp"
#include "../../keycore/platform/rp2350/tls_frame.hpp"
#include "../arm_common/report.hpp"
#include <mbedtls/sha256.h>
namespace {
volatile Word& reg(Word addr){ return *reinterpret_cast<volatile Word*>(addr); }
}
#include "isolation.hpp"
namespace {
volatile Word visited;
volatile bool active;
using keycore::rp2350::cmse_access::Window;
using keycore::rp2350::cmse_access::Service;
typedef Word (*Entry)() __attribute__((cmse_nonsecure_call));
typedef Word (*Operate)(Word) __attribute__((cmse_nonsecure_call));
bool service(Word port){
	if(active){ finish(110+port); }
	if(trial()!=1 || visited>=12 || port!=visited%4){ finish(120+port); }
	active=true;
	Window other(port==3?Service::Fido:Service::Tls);
	if(other){ finish(108); }
	// 通常側へ通信を依頼している間に、同じ入口と他の全入口を呼ぶ。
	const auto callback=reinterpret_cast<Entry>(reg(0x80000034)&~1u);
	if(callback()!=Stamp){ finish(101); }
	active=false;
	return visited++/4!=1;
}
Word used(Word base,Word end){
	while(base<end && reg(base)==Stamp){ base+=4; }
	return end-base;
}
}
namespace keycore { namespace rp2350 {
Word secureBegin(const AssertionPacket& packet){
	for(Byte b:packet){ if(b!=0xa5){ finish(102); } }
	Byte digest[32]{};
	if(mbedtls_sha256(packet.data(),packet.size(),digest,0) || digest[0]!=0x94){ finish(102); }
	return service(0)?Token:0;
}
Word securePoll(Word id,AssertionReply& out){
	if(id!=Token){ finish(103); }
	out[0]=1; out[1]=0x52;
	return service(1)?2:0;
}
Word secureCredentialPoll(Word id,CredentialReply& out){
	if(id!=Token){ finish(104); }
	out.size=2; out.bytes[1]=0x53;
	return service(2)?2:0;
}
TlsProgress secureTlsStep(const TlsFrame& in,TlsFrame& out){
	for(Byte b:in){ if(b!=0xa5){ finish(105); } }
	out.fill(0x54);
	return service(3)?TlsProgress::Advance:TlsProgress::Denied;
}
}}
extern "C" __attribute__((naked)) void reset(){
	asm volatile("ldr r0,=0x30004000\n msr msplim,r0\n ldr r1,=0x30008000\n ldr r2,=0x4b435354\n"
		"1: str r2,[r0],#4\n cmp r0,r1\n blo 1b\n dsb\n isb\n b start_secure");
}
extern "C" void start_secure(){
	reg(0xe000ed88)=0;
	asm volatile("dsb\n isb":::"memory");
	reg(0x50080014)=1;
	installIsolation();
	reg(0xe002ed08)=0x80000000;
	prepareStacks();
	visited=0; active=false;
	for(Word p=0x8003e000;p<0x80040000;p+=4){ reg(p)=Stamp; }
	const auto entry=reinterpret_cast<Operate>(reg(0x80000004)&~1u);
	if(Window(Service::Closed) || Window(static_cast<Service>(255)) || entry(12)!=Stamp){ finish(109); }
	for(Word step=0;step<(trial()==1?12u:4u);++step){
		const auto service=step%4==3?Service::Tls:Service::Fido;
		Window grant(service);
		if(!grant || Window(service) || entry(step)!=Stamp || active){ finish(106); }
	}
	if(entry(12)!=Stamp || visited!=(trial()==1?12u:0u)){ finish(106); }
	checkStacks(false);
	const Word s=used(0x30004000,0x30008000),n=used(0x8003e000,0x80040000);
	if(!s || !n || s>14336 || n>6144){ finish(107); }
	report("combined_calls",visited); report("combined_stack",s); report("combined_ns_stack",n);
	finish(0);
}
extern "C" __attribute__((section(".vectors"),used)) const std::uintptr_t vectors[]={
	0x30008000,(std::uintptr_t)reset,(std::uintptr_t)error,(std::uintptr_t)error,(std::uintptr_t)error,
	(std::uintptr_t)error,(std::uintptr_t)error,(std::uintptr_t)error};
#else
namespace {
volatile Byte& shared(Word address){ return *reinterpret_cast<volatile Byte*>(address); }
void fill(){ for(Word p=Base;p<End;++p){ shared(p)=0xa5; } }
void verify(Word port=0,bool ok=false){
	for(Word p=Base;p<End;++p){
		Byte expected=0xa5;
		const Word i=p-Base;
		if(port==1 && i>=128 && i<201){ expected=ok?(i==128?1:i==129?0x52:0):0; }
		if(port==2 && i>=256 && i<674){ expected=ok?(i==256?2:i==259?0x53:0):0; }
		if(port==3 && i>=3072 && i<4096){ expected=ok?0x54:0; }
		if(shared(p)!=expected){ finish(10+port); }
	}
}
Word invoke(Word port,Word shift=0){
	const Word key=Base+shift,tls=Base+2048+shift;
	if(port==0){ return keycore_assertion_begin(key,104); }
	if(port==1){ return keycore_assertion_poll(Token,key+128,73); }
	if(port==2){ return keycore_credential_poll(Token,key+256,418); }
	return keycore_tls_step(tls,tls+1024,1024);
}
void reject(){
	for(unsigned i=0;i<4;++i){
		if(invoke(i)){ finish(20+i); }
		verify();
	}
}
Word callback(){
	reject();
	asm volatile("svc 0":::"memory");
	return Stamp;
}
}
extern "C" void svc(){ reject(); }
extern "C" Word start_ns(Word step){
	fill();
	if(step==12){ reject(); return Stamp; }
	const Word i=step%4;
	// 通常側が入口を選び直しても、保護側が選択していない処理には進めない。
	for(Word other=0;other<4;++other){
		if((i==3)==(other==3)){ continue; }
		if(invoke(other)){ finish(60+other); }
		verify();
	}
	if(trial()==2){
		// 両シンボルを通常側の書込み可能な別の区画へ移したリンクも拒否する。
		if(invoke(i,i==3?Word(-2048):1024)){ finish(30+i); }
		verify();
		return Stamp;
	}
	asm volatile("svc 0":::"memory");
	if(invoke(i,1)){ finish(40+i); }
	verify();
	const bool ok=step/4!=1;
	if(invoke(i)!=(ok?(i?2u:Token):0u)){ finish(50+i); }
	verify(i,ok);
	return Stamp;
}
extern "C" __attribute__((section(".vectors"),used)) const std::uintptr_t vectors[]={
	0x80040000,(std::uintptr_t)start_ns,(std::uintptr_t)error,(std::uintptr_t)error,0,0,0,0,0,0,0,
	(std::uintptr_t)svc,0,(std::uintptr_t)callback};
#endif
