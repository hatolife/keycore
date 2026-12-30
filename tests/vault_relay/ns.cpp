#include "../../keycore/platform/rp2350/cmse_tls.h"
#ifdef KEYCORE_CMSE_SERVICES
#include <cstdint>
#include "../../keycore/platform/rp2350/cmse_assertion.h"
#include "../../keycore/platform/rp2350/cmse_credential.h"
extern "C" void credential_ns(std::uint32_t trial);
#endif
#include "../cmse/exit.hpp"
#include <initializer_list>

#define CHECK(x) do { if(!(x)){ finish(__LINE__); } }while(false)
namespace {
// QEMUの標準入出力。試験端点とのTLS通信だけを運ぶ。ファイルやコマンドの操作は行わない。
using Word=std::uint32_t;
Word semihost(Word kind,Word arg){
	register Word code asm("r0")=kind;
	register Word pointer asm("r1")=arg;
	asm volatile("bkpt 0xab":"+r"(code):"r"(pointer):"memory");
	return code;
}
void emit(const char* text){ semihost(4,reinterpret_cast<Word>(text)); }
int receiveChar(){ return static_cast<int>(semihost(7,0)); }
constexpr Word input=0x80020800,output=input+1024,top=0x80040000;
void error(){ finish(99); }
}
#include "wire.hpp"
#ifdef KEYCORE_CMSE_SERVICES
namespace {
constexpr Word mailbox=0x80020000;
void reject_fido(){
	CHECK(!keycore_assertion_begin(mailbox,104));
	CHECK(!keycore_assertion_poll(2,mailbox+128,73));
	CHECK(!keycore_credential_poll(1,mailbox+256,418));
}
Word fido(Word trial){
	auto* auth=reinterpret_cast<volatile Byte*>(mailbox);
	auto* tls=reinterpret_cast<volatile Byte*>(input);
	for(unsigned i=0;i<2048;++i){ tls[i]=0xb1; }
	CHECK(!keycore_tls_step(input,output,1024));
	credential_ns(trial);
	CHECK(!keycore_tls_step(input,output,1024));
	for(unsigned i=0;i<2048;++i){ CHECK(tls[i]==0xb1); }
	for(unsigned i=0;i<1024;++i){ auth[i]=0x5a; }
	return 0x135;
}
}
#endif
#ifdef KEYCORE_VAULT_RELAY_ANCHORS
#include "anchor_wire.hpp"
namespace {
volatile bool relaying=false,early=false;
Word anchor_io(Word slot,Word sending,Word count){
#ifdef KEYCORE_CMSE_SERVICES
	reject_fido();
#endif
	if(!early){
		// 保存先の接続準備中に通常側が取得処理を始めても、まだ有効な要求は存在しない。
		CHECK(!relaying);
		early=true;
		auto& reply=*reinterpret_cast<TlsFrame*>(output);
		reply.fill(0xff);
		CHECK(!keycore_tls_step(input,output,sizeof(TlsFrame)));
		for(auto byte:reply){ CHECK(byte==0xff); }
	}
	if(relaying){
		// HTTPSを処理中の通常側からの再入。処理中の出力には触れられない。
		CHECK(!keycore_tls_step(input,output,1024));
		auto* p=reinterpret_cast<volatile Byte*>(output);
		for(unsigned i=0;i<1024;++i){ CHECK(p[i]==0xff); }
	}
	return bridge(slot,sending,count,reinterpret_cast<Byte*>(0x80020400));
}
}
#endif

extern "C" void svc(){
#ifdef KEYCORE_CMSE_SERVICES
	reject_fido();
#endif
	CHECK(!keycore_tls_step(input,output,1024));
}
extern "C" Word start_ns(Word trial){
#ifdef KEYCORE_CMSE_SERVICES
	if(trial>=0x100){ return fido(trial-0x100); }
	reject_fido();
#endif
	// 正しい番地でも、読取り専用の出力、入力途中での領域終了なら呼び出せない。
	if(!trial){ return keycore_tls_step(input,output,1024); }
	auto& incoming=*reinterpret_cast<TlsFrame*>(input);
	auto& outgoing=*reinterpret_cast<TlsFrame*>(output);
	incoming={}; outgoing.fill(0xa5);
	auto& before=*reinterpret_cast<volatile Byte*>(input-1);
	auto& after=*reinterpret_cast<volatile Byte*>(output+1024);
	before=0x5a; after=0xa5;
	asm volatile("svc 0":::"memory");
	for(Word bad:std::initializer_list<Word>{input-1,input+1,output,0x10080000u,0x80000000u,0u,0xfffffc01u}){
		CHECK(!keycore_tls_step(bad,output,1024));
	}
	for(Word bad:std::initializer_list<Word>{output-1,output+1,input,0x10080000u,0x80000000u,0u,0xfffffc01u}){
		CHECK(!keycore_tls_step(input,bad,1024));
	}
	for(Word bad:std::initializer_list<Word>{0u,1023u,1025u,0xffffffffu}){ CHECK(!keycore_tls_step(input,output,bad)); }
	for(auto byte:outgoing){ CHECK(byte==0xa5); }
	const auto ok=transfer(trial,incoming,outgoing,[](){
#ifdef KEYCORE_CMSE_SERVICES
		reject_fido();
#endif
#ifdef KEYCORE_VAULT_RELAY_ANCHORS
		relaying=true;
#endif
		const auto status=static_cast<TlsProgress>(keycore_tls_step(input,output,sizeof(TlsFrame)));
#ifdef KEYCORE_VAULT_RELAY_ANCHORS
		relaying=false;
#endif
		return status;
	});
	CHECK(before==0x5a && after==0xa5);
	return ok;
}
extern "C" __attribute__((section(".vectors"),used)) const std::uintptr_t vectors[]={
	top,(std::uintptr_t)start_ns,(std::uintptr_t)error,(std::uintptr_t)error,0,0,0,0,0,0,0,(std::uintptr_t)svc,
#ifdef KEYCORE_VAULT_RELAY_ANCHORS
	(std::uintptr_t)error,(std::uintptr_t)anchor_io
#endif
};
