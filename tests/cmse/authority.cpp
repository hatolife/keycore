#include "../../keycore/platform/rp2350/cmse_assertion.h"
#include "exit.hpp"

extern "C" const std::uint8_t _binary_public_bin_start[],__trial[];
namespace {
using Word=std::uint32_t;
constexpr Word input=0x80020000,output=input+128,top=0x80040000;
void error(){ finish(99); }
void expect(bool pass,Word code){ if(!pass){ finish(code); } }
}
extern "C" void svc(){
	expect(!keycore_assertion_begin(input,104),21);
	expect(!keycore_assertion_poll(1,output,73),22);
}
extern "C" void start_ns(){
	const Word trial=reinterpret_cast<Word>(__trial);
	auto* request=reinterpret_cast<volatile std::uint8_t*>(input);
	auto* reply=reinterpret_cast<volatile std::uint8_t*>(output);
	for(unsigned i=0;i<104;++i){ request[i]=_binary_public_bin_start[i]; }
	for(unsigned i=0;i<74;++i){ reply[i]=0xff; }
	asm volatile("svc 0":::"memory");
	// 通常側だけでUV、回数、資格情報、clientDataHashを書き換えた場合を検査する。
	if(trial==9){ request[67]=1; }
	if(trial==10){ request[71]=2; }
	if(trial==11){ request[3]^=1; }
	if(trial==17){ request[72]^=1; }
	const bool deny=(trial>=7 && trial<=11) || trial==17;
	const auto ticket=keycore_assertion_begin(input,104);
	expect(ticket==(deny?0u:1u),1);
	for(unsigned i=0;i<104;++i){ request[i]=0xff; }
	if(!deny){
		const auto end=trial==12?28u:trial==18?1u:56u;
		for(unsigned i=1;i<=end;++i){
			const auto status=keycore_assertion_poll(trial==18?2:ticket,output,73);
			const bool ok=i==end && trial==1;
			expect(status==(i==end?(ok?2u:0u):1u),2);
			for(unsigned j=0;j<73;++j){ expect(reply[j]==(ok?_binary_public_bin_start[104+j]:0),3); }
			expect(reply[73]==0xff,4);
		}
	}
	expect(!keycore_assertion_poll(1,output,73),5);
	for(unsigned j=0;j<73;++j){ expect(reply[j]==0,6); }
	for(unsigned i=0;i<104;++i){ request[i]=_binary_public_bin_start[i]; }
	expect(reply[73]==0xff && !keycore_assertion_begin(input,104),7);
	finish(0);
}
extern "C" __attribute__((section(".vectors"),used)) const std::uintptr_t vectors[]={
	top,(std::uintptr_t)start_ns,(std::uintptr_t)error,(std::uintptr_t)error,0,0,0,0,0,0,0,(std::uintptr_t)svc};
