#include <keycore/recovery_device_id.hpp>
#include <cstdlib>
#include <iostream>
#include <cstring>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
namespace {
struct Store {
	RecoveryDeviceIdState state=RecoveryDeviceIdState::Virgin;
	RecoveryDeviceId id{};
	bool failWrite=false,uncertain=false,alterRead=false;
	unsigned writes=0;
	RecoveryDeviceIdState read(RecoveryDeviceId& out){ out=id; if(alterRead){ out.bytes[0]^=1; } return state; }
	template<class Guard> bool writeInitial(const RecoveryDeviceId& candidate,Guard guard){
		if(state!=RecoveryDeviceIdState::Virgin || failWrite || !guard()){ return false; }
		id=candidate; state=RecoveryDeviceIdState::Ready; ++writes; return !uncertain;
	}
};
void testCodec(){
	RecoveryDeviceId id; RecoveryDeviceIdText text;
	CHECK(!encodeRecoveryDeviceId(text,id) && text[0]==0);
	const char* valid="kc1-00112233445566778899aabbccddeeff";
	CHECK(decodeRecoveryDeviceId(id,valid,std::strlen(valid)) && id.bytes[0]==0 && id.bytes[15]==255);
	CHECK(encodeRecoveryDeviceId(text,id) && std::strcmp(text.data(),valid)==0);
	for(const char* bad:{"kc1-00000000000000000000000000000000","kc1-00112233445566778899AABBCCDDEEFF","kc2-00112233445566778899aabbccddeeff","00112233445566778899aabbccddeeff","kc1-00112233445566778899aabbccddeefg","kc1-00112233445566778899aabbccddeeff\n"}){ CHECK(!decodeRecoveryDeviceId(id,bad,std::strlen(bad)) && !id.valid()); }
	CHECK(!decodeRecoveryDeviceId(id,nullptr,36)); CHECK(!decodeRecoveryDeviceId(id,valid,35));
}
void testStore(){
	Store s; RecoveryDeviceId out; bool permitted=true; unsigned calls=0;
	auto guard=[&](){ return permitted; };
	auto rng=[&](std::uint8_t* p,std::size_t n){ ++calls; CHECK(n==16); for(std::size_t i=0;i<n;++i){ p[i]=static_cast<std::uint8_t>(i+1); } return true; };
	CHECK(!loadRecoveryDeviceId(out,s,guard) && !out.valid());
	permitted=false; CHECK(!initializeRecoveryDeviceId(out,s,rng,guard) && !calls && !s.writes); permitted=true;
	auto failing=[](std::uint8_t* p,std::size_t){ p[0]=1; return false; };
	auto zero=[](std::uint8_t*,std::size_t){ return true; };
	CHECK(!initializeRecoveryDeviceId(out,s,failing,guard) && !out.valid() && !s.writes);
	CHECK(!initializeRecoveryDeviceId(out,s,zero,guard) && !out.valid() && !s.writes);
	s.state=RecoveryDeviceIdState::Invalid; CHECK(!initializeRecoveryDeviceId(out,s,rng,guard) && !calls); s.state=RecoveryDeviceIdState::Virgin;
	s.failWrite=true; CHECK(!initializeRecoveryDeviceId(out,s,rng,guard) && calls==1 && !s.writes); s.failWrite=false;
	CHECK(initializeRecoveryDeviceId(out,s,rng,guard) && calls==2 && s.writes==1 && out==s.id);
	const auto stable=out; CHECK(!initializeRecoveryDeviceId(out,s,rng,guard) && calls==2 && s.writes==1 && !out.valid());
	CHECK(loadRecoveryDeviceId(out,s,guard) && out==stable);
	permitted=false; CHECK(!loadRecoveryDeviceId(out,s,guard) && !out.valid()); permitted=true;
	s.id={}; CHECK(!loadRecoveryDeviceId(out,s,guard) && !out.valid());
}
void testUncertain(){
	Store s; RecoveryDeviceId out; bool permitted=true;
	auto guard=[&](){ return permitted; };
	auto rng=[](std::uint8_t* p,std::size_t){ p[0]=9; return true; };
	s.uncertain=true; CHECK(!initializeRecoveryDeviceId(out,s,rng,guard) && !out.valid() && s.writes==1);
	CHECK(!initializeRecoveryDeviceId(out,s,rng,guard) && s.writes==1);
	CHECK(loadRecoveryDeviceId(out,s,guard) && out.bytes[0]==9);
	Store changed; auto revoke=[&](std::uint8_t* p,std::size_t){ p[0]=7; permitted=false; return true; };
	CHECK(!initializeRecoveryDeviceId(out,changed,revoke,guard) && !changed.writes && !out.valid());
	permitted=true;
	struct Altered : Store { RecoveryDeviceIdState read(RecoveryDeviceId& id){ auto state=Store::read(id); if(state==RecoveryDeviceIdState::Ready){ id.bytes[0]^=1; } return state; } } altered;
	CHECK(!initializeRecoveryDeviceId(out,altered,rng,guard) && !out.valid() && altered.writes==1);
}
}
int main(){ testCodec(); testStore(); testUncertain(); std::cout<<"Recovery device ID PASS\n"; }
