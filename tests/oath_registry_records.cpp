#include "registry_records.hpp"
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
struct Record { std::uint32_t id; const std::uint8_t* data; std::size_t size; };
using Bytes=std::array<std::uint8_t,OathRecordBytes>;
using Registry=OathRegistryRecords<2>;
Bytes record(char name,OathKind kind){
	Bytes p{}; p[0]='K'; p[1]='C'; p[2]='O'; p[3]='A'; p[4]=1; p[5]=static_cast<std::uint8_t>(kind); p[7]=6; if(kind==OathKind::Totp){ p[8]=30; } p[10]=20; p[14]=1; p[288]=name; p[544]=1; return p;
}
int main(){
	auto image=Registry::empty(); std::array<Record,3> records{{{1,image.data(),image.size()},{2,nullptr,0},{3,nullptr,0}}};
	OathRegistryIndex<2> index; std::uint64_t id=99;
	const auto a=record('a',OathKind::Totp),b=record('a',OathKind::Hotp),c=record('b',OathKind::Totp);
	CHECK(Registry::decode(records,index));
	CHECK(Registry::insert(records,image,a.data(),a.size(),id) && id==1 && records[1].id==2);
	CHECK(!Registry::insert(records,image,a.data(),a.size(),id) && id==1);
	CHECK(Registry::insert(records,image,b.data(),b.size(),id) && id==2);
	CHECK(!Registry::insert(records,image,c.data(),c.size(),id) && id==2);
	CHECK(!Registry::erase(records,image,99));
	CHECK(Registry::erase(records,image,1) && !records[1].data && !records[1].size && !Registry::erase(records,image,1));
	CHECK(Registry::insert(records,image,c.data(),c.size(),id) && id==3);
	CHECK(Registry::decode(records,index) && index.find(1)==2 && index.find(3)==0 && index.find(2)==1);
	auto bad=records; bad[1].size=0; CHECK(!Registry::decode(bad,index) && index.find(3)==0);
	bad=records; bad[2].data=c.data(); CHECK(!Registry::decode(bad,index));
	bad=records; bad[0].size--; CHECK(!Registry::erase(bad,image,3));
	CHECK(Registry::erase(records,image,3)); bad=records; bad[1].size=c.size(); bad[1].data=c.data(); CHECK(!Registry::decode(bad,index));
	auto invalid=c; invalid[4]=3; CHECK(!Registry::insert(records,image,invalid.data(),invalid.size(),id) && id==3);
	invalid[4]=2; invalid[24]=0x80; CHECK(!Registry::insert(records,image,invalid.data(),invalid.size(),id) && id==3);
	CHECK(Registry::decode(records,index) && index.find(2)==1 && index.find(3)==2);
	std::cout<<"OATH registry records PASS\n";
}
