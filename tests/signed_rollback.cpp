#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <vector>

#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<" "<<#x<<'\n'; std::exit(1); } }while(false)
#include "signed_rollback.hpp"

namespace {
using namespace rollback_test;
using Bytes=std::vector<Byte>;
Bytes read(const char* path){
	std::ifstream file(path,std::ios::binary);
	CHECK(file.good());
	return {std::istreambuf_iterator<char>(file),std::istreambuf_iterator<char>()};
}
void mutations(const Bundle& t){
	auto s=t.next;
	const auto width=Manifest::Size+s.size;
	Bytes record(s.packet,s.packet+width);
	s.packet=record.data();
	VerifiedRelease out;
	CHECK(s.verify(t.device,t.issuer,out));
	for(std::size_t i=0;i<Manifest::Size;++i){
		CHECK(!Manifest::verify(s.image(),s.size,s.packet,i,t.device,t.issuer,out) && out==VerifiedRelease{});
		record[i]^=1; CHECK(!s.verify(t.device,t.issuer,out)); record[i]^=1;
	}
	for(std::size_t i=width-288;i<width;++i){
		record[i]^=1; CHECK(!s.verify(t.device,t.issuer,out)); record[i]^=1;
	}
	auto size=s.size;
	for(std::size_t i=0;i<288;++i){
		s.size=size-288+i;
		CHECK(!s.verify(t.device,t.issuer,out));
	}
	s.size=size;
	auto d=t.device;
	d.role=otherRole(d.role);
	CHECK(!s.verify(d,t.issuer,out) && s.verify(t.device,t.issuer,out));
	auto issued=read("denied.mock");
	CHECK(issued.size()==38*width);
	for(std::size_t i=0;i<issued.size();i+=width){
		s.packet=issued.data()+i;
		CHECK(!s.verify(t.device,t.issuer,out));
	}
	issued=read("accepted.mock");
	CHECK(issued.size()==3*width);
	s.packet=issued.data();
	for(unsigned rollback:{24,25,47}){
		CHECK(s.verify(t.device,t.issuer,out) && out.firmware.rollback==rollback && out.firmware.rollbackBits==48);
		d=t.device;
		d.floor.minimum=rollback;
		CHECK(!s.verify(d,t.issuer,out));
		--d.floor.minimum;
		CHECK(s.verify(d,t.issuer,out));
		s.packet+=width;
	}
}
}
int main(int argc,char** argv){
	CHECK(argc==2 && argv[1][0]>='1' && argv[1][0]<='4' && !argv[1][1]);
	const auto bytes=read("rollback.mock");
	Bundle test(bytes.data(),bytes.size(),static_cast<Pico2Role>(argv[1][0]-'0'));
	Bytes simulated(Staging::Capacity+2,0x59);
	TestKey key;
	std::ifstream random("/dev/urandom",std::ios::binary);
	CHECK(random.read(reinterpret_cast<char*>(key.data()),key.size()));
	exercise(test,key,simulated.data()+1);
	mbedtls_platform_zeroize(key.data(),key.size());
	CHECK(simulated.front()==0x59 && simulated.back()==0x59);
	mutations(test);
	std::cout<<"Signed rollback: 38 denied releases, 3 boundaries, 488 changes, 488 truncations, both banks PASS\n";
}
