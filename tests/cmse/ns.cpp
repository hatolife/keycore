#include "../../keycore/platform/rp2350/cmse_assertion.h"
#include "exit.hpp"

#ifdef KEYCORE_CMSE_ELEMENT
extern "C" const std::uint8_t _binary_public_bin_start[],__trial[];
#endif
namespace {
#ifdef KEYCORE_CMSE_LAYOUT
constexpr std::uint32_t input=0x80020000,top=0x80040000;
#else
constexpr std::uint32_t input=0x80010000,top=0x80020000;
#endif
constexpr std::uint32_t output=input+128;
void error(){ finish(99); }
void expect(bool pass,std::uint32_t code){ if(!pass){ finish(code); } }
}
extern "C" void svc(){
	expect(!keycore_assertion_begin(input,104),21);
	expect(!keycore_assertion_poll(1,output,73),22);
}
extern "C" void start_ns(){
	auto* request=reinterpret_cast<volatile std::uint8_t*>(input);
	auto* reply=reinterpret_cast<volatile std::uint8_t*>(output);
#ifdef KEYCORE_CMSE_READONLY
	expect(!keycore_assertion_poll(1,output,73),25);
	for(unsigned i=0;i<73;++i){ expect(reply[i]==0x5a,26); }
	finish(0);
#endif
	for(unsigned i=0;i<104;++i){ request[i]=0; }
#ifdef KEYCORE_CMSE_ELEMENT
	request[0]=1; request[1]=1; request[67]=1; request[71]=7;
	for(unsigned i=0;i<32;++i){ request[3+i]=0x34; request[35+i]=0x12; request[72+i]=0x56; }
#else
	request[0]=1; request[1]=1; request[3]=4; request[35]=5; request[67]=1; request[72]=6;
#endif
	for(unsigned i=0;i<74;++i){ reply[i]=0xff; }
	asm volatile("svc 0":::"memory");
	const std::uint32_t bad[]={0,0x30000000,0x10010000,0x80000000,0xfffffffc,input+1,output+1};
	for(auto address:bad){
		expect(!keycore_assertion_begin(address,104),1);
		expect(!keycore_assertion_poll(1,address,73),2);
	}
#ifdef KEYCORE_CMSE_DENY
	// リンカが誤ってSecure領域を共有領域として指定した場合を検査する。
	expect(!keycore_assertion_begin(input,104),23);
	expect(!keycore_assertion_poll(1,output,73),24);
	expect(!keycore_assertion_begin(0x30000000,104),3);
	expect(!keycore_assertion_poll(1,0x30000080,73),4);
	for(unsigned i=0;i<74;++i){ expect(reply[i]==0xff,5); }
	finish(0);
#else
	const std::uint32_t sizes[]={0,1,72,74,103,105,0xffffffff};
	for(auto size:sizes){
		expect(!keycore_assertion_begin(input,size),6);
		expect(!keycore_assertion_poll(1,output,size),7);
	}
	for(unsigned i=0;i<74;++i){ expect(reply[i]==0xff,8); }
	const unsigned changed[]={0,1,2,3,35,67,72};
	for(auto pos:changed){
		request[pos]=request[pos]^1;
		expect(!keycore_assertion_begin(input,104),9);
		request[pos]=request[pos]^1;
	}
	const auto ticket=keycore_assertion_begin(input,104);
	expect(ticket==1 && !keycore_assertion_begin(input,104),10);
	for(unsigned i=0;i<104;++i){ request[i]=0xff; }
	expect(!keycore_assertion_poll(2,output,73),11);
	for(unsigned i=0;i<73;++i){ expect(reply[i]==0,12); }
	for(unsigned step=0;step<5;++step){
		expect(keycore_assertion_poll(ticket,output,73)==1,13);
		for(unsigned i=0;i<73;++i){ expect(reply[i]==0,14); }
	}
#ifdef KEYCORE_CMSE_ELEMENT
	const bool success=reinterpret_cast<std::uintptr_t>(__trial)==1;
	expect(keycore_assertion_poll(ticket,output,73)==(success?2u:0u),15);
	for(unsigned i=0;i<73;++i){ expect(reply[i]==(success?_binary_public_bin_start[i]:0),16); }
	expect(reply[73]==0xff,17);
#else
	expect(keycore_assertion_poll(ticket,output,73)==2,15);
	expect(reply[0]==1 && reply[1]==0xa5 && reply[73]==0xff,16);
	for(unsigned i=2;i<73;++i){ expect(reply[i]==0,17); }
#endif
	expect(!keycore_assertion_poll(ticket,output,73),18);
	for(unsigned i=0;i<73;++i){ expect(reply[i]==0,19); }
	expect(reply[73]==0xff && !keycore_assertion_begin(input,104),20);
	finish(0);
#endif
}
extern "C" __attribute__((section(".vectors"),used)) const std::uintptr_t vectors[]={
	top,(std::uintptr_t)start_ns,(std::uintptr_t)error,(std::uintptr_t)error,0,0,0,0,0,0,0,(std::uintptr_t)svc};
