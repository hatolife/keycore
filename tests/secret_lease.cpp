#include <secret_lease.hpp>
#include <cstdlib>
#include <iostream>
#include <type_traits>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using Lease=SecretLease<32>;
static_assert(!std::is_copy_constructible<Lease>::value && !std::is_move_constructible<Lease>::value,"lease must not be copied or moved");
void testLease(){
	Lease manager,feature;
	std::uint32_t t=100, generation=1; bool permitted=true;
	const std::uint8_t* seen=nullptr;
	auto now=[&](){ return t; };
	auto guard=[&](){ return permitted; };
	auto load=[](SecretBuffer<32>& key){ std::fill_n(key.data(),key.size(),0xa5); return true; };
	auto use=[&](const SecretBuffer<32>& key){ seen=key.data(); for(std::size_t i=0;i<key.size();++i){ CHECK(seen[i]==0xa5); } return true; };
	auto cleared=[&](){ CHECK(seen); for(std::size_t i=0;i<32;++i){ CHECK(seen[i]==0); } };
	CHECK(!manager.use(generation,now,guard,use));
	CHECK(!manager.unlock(generation,{0,40},now,guard,load));
	CHECK(!manager.unlock(generation,{40,20},now,guard,load));
	CHECK(!manager.unlock(generation,{20,0x80000000u},now,guard,load));
	CHECK(!manager.unlock(0,{20,40},now,guard,load));
	CHECK(manager.unlock(generation,{10,30},now,guard,load));
	CHECK(feature.unlock(generation,{20,40},now,guard,load));
	CHECK(manager.use(generation,now,guard,use));
	t=109; CHECK(manager.poll(generation,t));
	t=110; CHECK(!manager.poll(generation,t)); cleared(); CHECK(feature.poll(generation,t));
	CHECK(feature.use(generation,now,guard,use));
	t=125; CHECK(feature.use(generation,now,guard,use));
	t=139; CHECK(feature.use(generation,now,guard,use));
	t=140; CHECK(!feature.poll(generation,t)); cleared();
	CHECK(manager.unlock(generation,{10,30},now,guard,load)); CHECK(manager.use(generation,now,guard,use));
	CHECK(!manager.poll(++generation,t)); cleared();
	CHECK(manager.unlock(generation,{10,30},now,guard,load)); CHECK(manager.use(generation,now,guard,use));
	permitted=false; CHECK(!manager.use(generation,now,guard,use)); cleared();
	permitted=true; CHECK(manager.unlock(generation,{10,30},now,guard,load)); CHECK(manager.use(generation,now,guard,use));
	CHECK(!manager.use(generation,now,guard,[](const SecretBuffer<32>&){ return false; })); cleared();
	CHECK(manager.unlock(generation,{10,30},now,guard,load)); CHECK(manager.use(generation,now,guard,use));
	CHECK(!manager.unlock(generation,{10,30},now,guard,[](SecretBuffer<32>& key){ key.data()[0]=99; return false; })); cleared();
	CHECK(!manager.unlock(generation,{10,30},now,guard,[&](SecretBuffer<32>& key){ load(key); permitted=false; return true; }));
	permitted=true; CHECK(!manager.unlock(generation,{10,30},now,guard,[&](SecretBuffer<32>& key){ load(key); t+=10; return true; }));
	t=0xfffffffbu; CHECK(manager.unlock(generation,{10,30},now,guard,load)); t=2; CHECK(manager.use(generation,now,guard,use));
	t=1; CHECK(!manager.poll(generation,t)); cleared();
	CHECK(manager.unlock(generation,{10,30},now,guard,load)); CHECK(manager.use(generation,now,guard,use));
	CHECK(!manager.use(generation,now,guard,[&](const SecretBuffer<32>&){ t+=10; return true; })); cleared();
	CHECK(manager.unlock(generation,{10,30},now,guard,load)); CHECK(manager.use(generation,now,guard,use));
	bool called=false;
	CHECK(!manager.use(generation,now,[&](){ t+=10; return true; },[&](const SecretBuffer<32>&){ called=true; return true; })); CHECK(!called); cleared();
	CHECK(manager.unlock(generation,{10,30},now,guard,load)); CHECK(manager.use(generation,now,guard,use));
	try{ manager.use(generation,now,guard,[](const SecretBuffer<32>&)->bool{ throw 1; }); CHECK(false); }catch(int){ cleared(); }
	CHECK(manager.unlock(generation,{10,30},now,guard,load)); CHECK(manager.use(generation,now,guard,use)); manager.lock(); cleared();
}
int main(){ testLease(); std::cout<<"secret lease tests PASS\n"; }
