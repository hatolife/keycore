#include "../keycore/platform/rp2350/assertion_verification.hpp"
#include <iostream>
#include <cstdlib>
#define CHECK(x) do { if(!(x)){ std::cerr<<"case "<<ordinal<<" line "<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)

namespace {
using namespace keycore;
using Byte=std::uint8_t;
unsigned ordinal=0;
void read(Byte* out,std::size_t n){ CHECK(std::cin.read(reinterpret_cast<char*>(out),n)); }
void rejected(AssertionCommand& c,const Byte* data,std::size_t n,const SecretBuffer<32>& token){
	CHECK(!c.parse(data,n) && !c.ready() && !c.withProof() && !c.authenticated(token));
	CHECK(c.rp()==ElementHash{} && c.credential()==ElementHash{} && c.client()==ElementHash{} && c.command()==ElementHash{});
}
void verify(AssertionCommand& cmd,const SecretBuffer<32>& token){
	using namespace keycore::rp2350;
	using Word=std::uint32_t;
	constexpr unsigned cases=30;
	for(unsigned i=0;i<cases;++i){
		AssertionOperation op{{{1}},{{2}},13,5,12,3,1000,cmd.command(),true};
		Word now=1500;
		if(i==1){ op.start=UINT32_MAX-25; now=30; }
		if(i==2){ op.channel=0; }
		if(i==3){ op.channel=UINT32_MAX; }
		if(i==4){ op.serial=0; }
		if(i==5){ op.device={}; }
		if(i==6){ op.key={}; }
		if(i==7){ op.usb=0; }
		if(i==8){ op.generation=0; }
		if(i==9){ op.command[1]^=1; }
		AssertionVerification proof;
		proof.operation=op; proof.issued=op.start-50; proof.duration=551;
		proof.rp=cmd.rp(); proof.verified=true; proof.permissions=2;
		std::copy_n(token.data(),token.size(),proof.token.data());
		switch(i){
		case 10: ++op.serial; break;
		case 11: ++op.usb; break;
		case 12: ++op.channel; break;
		case 13: ++op.generation; break;
		case 14: ++op.device[0]; break;
		case 15: ++op.key[0]; break;
		case 16: op.requireUv=false; break;
		case 17: ++op.start; break;
		case 18: proof.token.data()[17]^=1; break;
		case 19: ++proof.rp[5]; break;
		case 20: proof.verified=false; break;
		case 21: proof.permissions=1; break;
		case 22: proof.permissions=3; break;
		case 23: proof.duration=0; break;
		case 24: proof.duration=30001; break;
		case 25: ++now; break;
		case 26: proof.issued=now+1; break;
		case 27: now=op.start+30000; proof.issued=now; break;
		case 28: now=op.start-1; break;
		case 29: proof.discard(); break;
		}
		CHECK(proof.take(cmd,op,now)==(i<2));
		CHECK(std::all_of(proof.token.data(),proof.token.data()+32,[](Byte x){ return !x; }));
		std::copy_n(token.data(),token.size(),proof.token.data());
		CHECK(!proof.take(cmd,op,now));
	}
	std::cout<<"One-use verification: 2 accepted including tick wrap, 28 refusals, token wiping and replay PASS\n";
}
void test(){
	AssertionCommand cmd;
	SecretBuffer<32> token,empty;
	read(token.data(),token.size());
	rejected(cmd,nullptr,1,token);
	unsigned valid=0,bad=0,hmac=0,cuts=0;
	bool largest=false;
	for(int code;(code=std::cin.get())!=EOF;){
		++ordinal;
		std::array<Byte,AssertionCommand::Limit+1> data;
		Byte length[2];
		read(length,2);
		const auto n=unsigned(length[0])+256u*length[1];
		CHECK(n<=data.size());
		read(data.data(),n);
		if(code==0){
			rejected(cmd,data.data(),n,token);
			++bad;
			continue;
		}
		CHECK(cmd.parse(data.data(),n) && cmd.ready() && cmd.withProof()==(code!=1));
		CHECK(cmd.authenticated(token)==(code==2) && !cmd.authenticated(empty));
		if(code==3){ ++hmac; continue; }
		CHECK(code==1 || code==2);
		ElementHash rp,credential,client,command;
		read(rp.data(),32); read(credential.data(),32); read(client.data(),32); read(command.data(),32);
		CHECK(cmd.rp()==rp && cmd.credential()==credential && cmd.client()==client && cmd.command()==command);
		if(code==2 && n==AssertionCommand::Limit){ verify(cmd,token); }
		largest|=n==AssertionCommand::Limit;
		++valid;
		for(unsigned i=0;i<n;++i){
			rejected(cmd,data.data(),i,token);
			++cuts;
		}
	}
	CHECK(std::cin.eof() && largest && valid==280 && cuts==105725 && bad==95 && hmac==64);
	std::cout<<"CTAP2 getAssertion: "<<valid<<" Python-FIDO2 requests, "<<cuts<<" truncations, "<<bad
		<<" invalid inputs, "<<hmac<<" modified proofs or hashes PASS\n";
}
}
int main(){ test(); }
