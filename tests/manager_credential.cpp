#include <manager_credential.hpp>
#include <cstdlib>
#include <cstring>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using V=ManagerVerifyResult;
bool zero(const SecretBuffer<32>& b){ for(std::size_t i=0;i<b.size();++i){ if(b.data()[i]){ return false; } } return true; }
void testCredential(){
	const auto* password=reinterpret_cast<const std::uint8_t*>("test passphrase"); constexpr std::size_t length=15;
	const std::uint8_t expectedVerifier[32]={0x78,0xf7,0xdd,0xfc,0x57,0x87,0xf8,0xca,0xe8,0xd6,0x3a,0x4e,0x83,0xa5,0x98,0xda,0xb9,0x39,0x6c,0x65,0x3e,0x44,0x4c,0xed,0xc5,0x51,0xfe,0x20,0x45,0x76,0x8b,0x77};
	const std::uint8_t expectedWrap[32]={0x0c,0x8d,0x4e,0xa7,0x4e,0x0c,0xc4,0x2d,0x4f,0xaa,0xb5,0x76,0x34,0x89,0x73,0xf4,0x59,0x47,0xa6,0x74,0x23,0x7b,0xa9,0xd7,0xb4,0x31,0x39,0xcc,0x3d,0x36,0xe2,0x66};
	auto rng=[](std::uint8_t* p,std::size_t n){ for(std::size_t i=0;i<n;++i){ p[i]=static_cast<std::uint8_t>(i+1); } return true; };
	ManagerCredential record; SecretBuffer<32> wrapping;
	CHECK(createManagerCredential(record,7,ManagerKdfMin,password,length,rng));
	CHECK(std::memcmp(record.verifier.data(),expectedVerifier,32)==0);
	CHECK(verifyManagerCredential(record,7,password,length,&wrapping)==V::Match && std::memcmp(wrapping.data(),expectedWrap,32)==0);
	CHECK(verifyManagerCredential(record,7,password,length-1,&wrapping)==V::Mismatch && zero(wrapping));
	CHECK(verifyManagerCredential(record,7,password,length)==V::Match);
	for(unsigned mode=0;mode<6;++mode){
		auto invalid=record;
		switch(mode){ case 0: invalid.version=2; break; case 1: invalid.generation=0; break; case 2: invalid.iterations=ManagerKdfMin-1; break; case 3: invalid.iterations=ManagerKdfMax+1; break; case 4: invalid.salt={}; break; case 5: invalid.generation=8; break; }
		std::memset(wrapping.data(),0xff,32); CHECK(verifyManagerCredential(invalid,7,password,length,&wrapping)==V::Error && zero(wrapping));
	}
	CHECK(verifyManagerCredential(record,7,nullptr,length,&wrapping)==V::Mismatch && zero(wrapping));
	CHECK(verifyManagerCredential(record,7,password,129,&wrapping)==V::Mismatch && zero(wrapping));
	auto corrupt=record; corrupt.verifier[0]^=1;
	CHECK(verifyManagerCredential(corrupt,7,password,length,&wrapping)==V::Mismatch && zero(wrapping));
	CHECK(!createManagerCredential(record,8,ManagerKdfMin,password,length,[](std::uint8_t*,std::size_t){ return false; }));
	CHECK(!createManagerCredential(record,8,ManagerKdfMin,password,length,[](std::uint8_t*,std::size_t){ return true; }));
	CHECK(!createManagerCredential(record,8,ManagerKdfMin-1,password,length,rng));
	CHECK(!createManagerCredential(record,8,ManagerKdfMin,password,7,rng));
	CHECK(record.generation==7 && std::memcmp(record.verifier.data(),expectedVerifier,32)==0);
}
int main(){ testCredential(); std::cout<<"manager credential tests PASS\n"; }
