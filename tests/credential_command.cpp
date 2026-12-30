#include "../keycore/platform/rp2350/credential_verification.hpp"
#include <iostream>
#include <cstdlib>

#define CHECK(x) do { if(!(x)){ std::cerr<<"case "<<ordinal<<" line "<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)

namespace {
using namespace keycore;
using Byte=std::uint8_t;
unsigned ordinal=0;
#include "ctap_verification.hpp"

void read(Byte* out,std::size_t n){ CHECK(std::cin.read(reinterpret_cast<char*>(out),n)); }
void rejected(CredentialCommand& c,const Byte* data,std::size_t n,const SecretBuffer<32>& token){
	CHECK(!c.parse(data,n) && !c.ready() && !c.withProof() && !c.authenticated(token));
	CHECK(c.rp()==ElementHash{} && c.client()==ElementHash{} && c.command()==ElementHash{});
	CHECK(!c.userSize() && !c.excluded() && !c.credProtect());
	CHECK(std::all_of(c.user(),c.user()+64,[](Byte x){ return !x; }));
	for(unsigned i=0;i<4;++i){ CHECK(c.exclusions()[i]==ElementHash{}); }
}

void test(){
	CredentialCommand cmd;
	SecretBuffer<32> token,empty;
	read(token.data(),token.size());
	rejected(cmd,nullptr,1,token);
	unsigned valid=0,bad=0,proof=0,cuts=0;
	bool largest=false;
	for(int code;(code=std::cin.get())!=255;){
		++ordinal;
		CHECK(code>=0 && code<=2);
		Byte size[2];
		read(size,2);
		const auto n=unsigned(size[0])+256u*size[1];
		std::array<Byte,CredentialCommand::Limit+1> data{};
		CHECK(n<=data.size());
		read(data.data(),n);
		if(!code){
			rejected(cmd,data.data(),n,token);
			++bad;
			continue;
		}
		CHECK(cmd.parse(data.data(),n) && cmd.ready() && cmd.withProof());
		CHECK(cmd.authenticated(token)==(code==1) && !cmd.authenticated(empty));
		if(code==2){ ++proof; continue; }
		ElementHash rp,client,digest;
		read(rp.data(),32); read(client.data(),32); read(digest.data(),32);
		CHECK(cmd.rp()==rp && cmd.client()==client && cmd.command()==digest);
		Byte lengths[3];
		read(lengths,3);
		CHECK(lengths[0]==cmd.userSize() && lengths[1]==cmd.excluded() && lengths[2]==cmd.credProtect());
		SecretBuffer<64> user;
		read(user.data(),cmd.userSize());
		CHECK(!mbedtls_ct_memcmp(user.data(),cmd.user(),64));
		for(unsigned i=0;i<cmd.excluded();++i){
			ElementHash hash;
			read(hash.data(),32);
			CHECK(cmd.exclusions()[i]==hash);
		}
		if(n==CredentialCommand::Limit){ verify<rp2350::CredentialVerification>(cmd,token,1); largest=true; }
		for(unsigned i=0;i<n;++i){ rejected(cmd,data.data(),i,token); ++cuts; }
		++valid;
	}
	CHECK(std::cin.get()==EOF && largest && valid==259 && cuts==90487 && bad==91 && proof==64);
	std::cout<<"CTAP2 makeCredential: "<<valid<<" Python-FIDO2 commands, "<<cuts<<" truncations, "
		<<bad<<" invalid inputs, "<<proof<<" modified proofs or hashes PASS\n";
}
}
int main(){ test(); }
