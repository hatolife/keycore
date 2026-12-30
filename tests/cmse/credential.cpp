#include "../../keycore/platform/rp2350/cmse_credential.h"
#include "../../keycore/platform/rp2350/cmse_assertion.h"
#include "exit.hpp"

extern "C" const std::uint8_t _binary_public_bin_start[],__trial[];
namespace {
using Word=std::uint32_t;
using Byte=std::uint8_t;
constexpr Word base=0x80020000,output=base+256,size=418,top=0x80040000;
#ifndef KEYCORE_CMSE_SERVICES
void error(){ finish(99); }
#endif
void expect(bool pass,Word code){ if(!pass){ finish(code); } }
}
#ifndef KEYCORE_CMSE_SERVICES
extern "C" void svc(){
	expect(!keycore_credential_poll(1,output,size),21);
}
#endif
extern "C" void credential_ns(Word trial){
	auto* request=reinterpret_cast<volatile Byte*>(base);
	auto* signature=reinterpret_cast<volatile Byte*>(base+128);
	auto* reply=reinterpret_cast<volatile Byte*>(output);
	for(unsigned i=0;i<size+1;++i){ reply[i]=0xff; }
	reply[-1]=0xee;
	asm volatile("svc 0":::"memory");
	// 不正な出力先と長さでは進行も書込みも認めない。
	expect(!keycore_credential_poll(1,base+128,size) && !keycore_credential_poll(1,output+1,size) &&
		!keycore_credential_poll(1,output-1,size) && !keycore_credential_poll(1,0xfffffff0,size) &&
		!keycore_credential_poll(1,0x10080000,size) && !keycore_credential_poll(1,output,size-1) &&
		!keycore_credential_poll(1,output,size+1) && !keycore_credential_poll(1,output,0xffffffff),1);
	for(unsigned j=0;j<=size;++j){ expect(reply[j]==0xff,2); }
	const bool created=trial==1 || trial>=23;
	const auto last=(trial>=2 && trial<=5) || trial==20?1u:trial>=7 && trial<=9?28u:56u;
	for(unsigned i=1;i<=last;++i){
		const auto status=keycore_credential_poll(trial==20?2:1,output,size);
		const bool ok=i==last && created;
		expect(status==(i==last?(ok?2u:0u):1u),3);
		for(unsigned j=0;j<size;++j){
			expect(reply[j]==(ok?_binary_public_bin_start[j]:0),4);
			reply[j]=0xaa;
		}
		expect(reply[-1]==0xee && reply[size]==0xff,5);
	}
	expect(!keycore_credential_poll(1,output,size),6);
	for(unsigned j=0;j<size;++j){ expect(!reply[j],7); }
	if(created){
		for(unsigned i=0;i<104;++i){ request[i]=_binary_public_bin_start[size+i]; }
		for(unsigned i=0;i<74;++i){ signature[i]=0xff; }
		if(trial==23){ request[67]=1; }
		const auto ticket=keycore_assertion_begin(base,104);
		expect(ticket==(trial==23?0u:2u),8);
		for(unsigned i=0;i<104;++i){ request[i]=0xff; }
		if(ticket){
			const auto end=trial==24?1u:56u;
			for(unsigned i=1;i<=end;++i){
				const auto status=keycore_assertion_poll(trial==24?1u:ticket,base+128,73);
				const bool ok=trial==1 && i==end;
				expect(status==(i==end?(ok?2u:0u):1u),9);
				for(unsigned j=0;j<73;++j){ expect(signature[j]==(ok?_binary_public_bin_start[size+104+j]:0),10); }
				expect(signature[73]==0xff,11);
			}
		}
		expect(!keycore_assertion_poll(2,base+128,73),12);
		for(unsigned j=0;j<73;++j){ expect(!signature[j],13); }
	}
	expect(reply[-1]==0xee && reply[size]==0xff,14);
}
#ifndef KEYCORE_CMSE_SERVICES
extern "C" void start_ns(){
	credential_ns(reinterpret_cast<Word>(__trial));
	finish(0);
}
extern "C" __attribute__((section(".vectors"),used)) const std::uintptr_t vectors[]={
	top,(std::uintptr_t)start_ns,(std::uintptr_t)error,(std::uintptr_t)error,0,0,0,0,0,0,0,(std::uintptr_t)svc};
#endif
