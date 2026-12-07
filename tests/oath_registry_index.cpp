#include "registry_index.hpp"
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
int main(){
	using Index=OathRegistryIndex<2>; Index index; std::uint64_t id=99;
	CHECK(index.find(0)==2 && index.idAt(2)==0 && !index.insert(2,id) && id==99);
	CHECK(index.insert(0,id) && id==1 && index.find(1)==0);
	CHECK(!index.insert(0,id) && id==1);
	CHECK(index.insert(1,id) && id==2);
	CHECK(index.erase(1) && !index.erase(1) && index.find(1)==2);
	const auto saved=index.encode(); Index reboot; CHECK(reboot.decode(saved.data(),saved.size()));
	CHECK(reboot.insert(0,id) && id==3 && reboot.find(1)==2 && reboot.find(3)==0);
	const auto current=reboot.encode();
	for(std::size_t i=0;i<8;++i){ auto bad=current; bad[i]^=0xff; CHECK(!reboot.decode(bad.data(),bad.size()) && reboot.encode()==current); }
	CHECK(!reboot.decode(nullptr,current.size()) && !reboot.decode(current.data(),current.size()-1));
	auto bad=current; bad[16]=2; CHECK(!reboot.decode(bad.data(),bad.size()) && reboot.encode()==current);
	bad=current; bad[16]=4; CHECK(!reboot.decode(bad.data(),bad.size()) && reboot.encode()==current);
	CHECK(reboot.erase(2) && reboot.erase(3)); const auto empty=reboot.encode();
	CHECK(index.decode(empty.data(),empty.size()) && index.insert(1,id) && id==4);
	auto exhausted=empty; for(std::size_t i=8;i<16;++i){ exhausted[i]=0xff; }
	CHECK(index.decode(exhausted.data(),exhausted.size()) && !index.insert(0,id) && id==4);
	std::cout<<"OATH registry index PASS\n";
}
