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
#include "ctap_verification.hpp"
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
		if(code==2 && n==AssertionCommand::Limit){ verify<rp2350::AssertionVerification>(cmd,token,2); }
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
