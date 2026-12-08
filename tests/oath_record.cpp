#include "../keycore/auth/oath/record.hpp"
#include <array>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using Packet=std::array<std::uint8_t,OathRecordBytes>;
void testRecord(){
	Packet p{{'K','C','O','A',1,0,1,8,60,0,20,0,7,0,5}};
	std::memcpy(p.data()+32,"Example",7); std::memcpy(p.data()+288,"alice",5); std::memcpy(p.data()+544,"12345678901234567890",20);
	OathRecordView v; CHECK(viewOathRecord(p.data(),p.size(),v) && v.kind==OathKind::Totp && v.hash==1 && v.digits==8 && v.period==60 && v.seedSize==20 && v.seed==p.data()+544);
	auto invalid=[&](std::size_t index,std::uint8_t value){ auto bad=p; bad[index]=value; CHECK(!viewOathRecord(bad.data(),bad.size(),v) && !v.seed && !v.account && !v.issuer); };
	invalid(0,0); invalid(4,3); invalid(5,2); invalid(6,3); invalid(7,7); invalid(8,14); invalid(8,121); invalid(10,15); invalid(10,129); invalid(13,2); invalid(14,0); invalid(16,1); invalid(24,1); invalid(32,0x80); invalid(32,0x1f); invalid(39,1); invalid(293,1); invalid(564,1);
	for(std::size_t i=0;i<p.size();++i){ CHECK(!viewOathRecord(p.data(),i,v) && !v.seed); }
	CHECK(!viewOathRecord(nullptr,p.size(),v));
	p[32]=0xc2; p[33]=0x80; CHECK(!viewOathRecord(p.data(),p.size(),v)); p[33]=0xa0; CHECK(viewOathRecord(p.data(),p.size(),v));
	p[5]=1; p[8]=0; p[16]=0xfe; for(unsigned i=17;i<24;++i){ p[i]=0xff; }
	CHECK(viewOathRecord(p.data(),p.size(),v) && v.kind==OathKind::Hotp && v.counter==UINT64_MAX-1); p[16]=0xff; CHECK(!viewOathRecord(p.data(),p.size(),v));
}
void testPolicyRecord(){
	Packet p{{'K','C','O','A',2,1,0,6,0,0,20,0,7,0,5}};
	std::memcpy(p.data()+32,"Example",7); std::memcpy(p.data()+288,"alice",5); std::memcpy(p.data()+544,"12345678901234567890",20);
	p[24]=5; p[25]=1; p[26]=4;
	OathRecordView v; OathMetadata m;
	CHECK(viewOathRecord(p.data(),p.size(),v) && v.policy.enabled==5 && v.policy.fresh==1 && v.policy.physical==4);
	CHECK(readOathMetadata(p.data(),p.size(),m) && m.policy.enabled==5 && m.policy.fresh==1 && m.policy.physical==4);
	const auto original=p; CHECK(advanceOathRecordCounter(p.data(),p.size(),0) && std::equal(p.begin()+24,p.end(),original.begin()+24));
	for(auto index:{24,25,26,27,31}){ auto bad=original; bad[index]|=0x80; CHECK(!viewOathRecord(bad.data(),bad.size(),v,true)); }
	p=original; p[25]=2; CHECK(!viewOathRecord(p.data(),p.size(),v)); p=original; p[26]=8; CHECK(!viewOathRecord(p.data(),p.size(),v));
	p=original; p[24]=p[25]=p[26]=0; CHECK(viewOathRecord(p.data(),p.size(),v) && !v.policy.enabled);
	p=original; p[4]=1; CHECK(!viewOathRecord(p.data(),p.size(),v)); p[24]=p[25]=p[26]=0; CHECK(viewOathRecord(p.data(),p.size(),v) && v.policy.enabled==OathRecordPolicy::All && !v.policy.fresh && !v.policy.physical);
}
void testStoredRecord(){
	Packet p{{'K','C','O','A',1,1,0,6,0,0,20,0,7,0,5}};
	std::memcpy(p.data()+32,"Example",7); std::memcpy(p.data()+288,"alice",5); std::memcpy(p.data()+544,"12345678901234567890",20);
	OathMetadata m; CHECK(readOathMetadata(p.data(),p.size(),m) && m.kind==OathKind::Hotp && m.hash==0 && m.digits==6 && !m.exhausted);
	CHECK(m.issuerSize==7 && m.accountSize==5 && std::memcmp(m.issuer.data(),"Example",7)==0 && std::memcmp(m.account.data(),"alice",5)==0);
	const auto initial=p; CHECK(!advanceOathRecordCounter(p.data(),p.size(),1) && p==initial);
	CHECK(advanceOathRecordCounter(p.data(),p.size(),0) && p[16]==1);
	CHECK(!advanceOathRecordCounter(p.data(),p.size(),0) && p[16]==1);
	p[16]=0xfe; for(unsigned i=17;i<24;++i){ p[i]=0xff; }
	CHECK(advanceOathRecordCounter(p.data(),p.size(),UINT64_MAX-1));
	OathRecordView v; CHECK(!viewOathRecord(p.data(),p.size(),v)); CHECK(viewOathRecord(p.data(),p.size(),v,true) && v.counter==UINT64_MAX);
	CHECK(readOathMetadata(p.data(),p.size(),m) && m.exhausted);
	const auto exhausted=p; CHECK(!advanceOathRecordCounter(p.data(),p.size(),UINT64_MAX) && p==exhausted);
	p[24]=1; CHECK(!readOathMetadata(p.data(),p.size(),m) && !m.issuerSize && !m.accountSize && !m.exhausted);
	CHECK(!advanceOathRecordCounter(p.data(),p.size(),0));
	p=initial; p[5]=0; p[8]=30; CHECK(!advanceOathRecordCounter(p.data(),p.size(),0));
}
void testBrowserRecord(){
	Packet p{}; std::cin.read(reinterpret_cast<char*>(p.data()),p.size()); CHECK(std::cin.gcount()==static_cast<std::streamsize>(p.size()) && std::cin.peek()==EOF);
	OathRecordView v; CHECK(viewOathRecord(p.data(),p.size(),v) && v.kind==OathKind::Totp && v.hash==1 && v.digits==8 && v.period==60 && v.seedSize==20 && v.issuerSize==7 && v.accountSize==5);
	CHECK(std::memcmp(v.seed,"12345678901234567890",20)==0 && std::memcmp(v.issuer,"Example",7)==0 && std::memcmp(v.account,"alice",5)==0);
	volatile std::uint8_t* b=p.data(); for(std::size_t i=0;i<p.size();++i){ b[i]=0; }
}
int main(int argc,char** argv){ if(argc==2 && std::strcmp(argv[1],"--stdin")==0){ testBrowserRecord(); }else{ CHECK(argc==1); testRecord(); testStoredRecord(); testPolicyRecord(); } std::cout<<"OATH record PASS\n"; }
