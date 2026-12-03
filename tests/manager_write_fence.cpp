#include <keycore/manager_write_fence.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
void testFence(){
	ManagerWriteFence f;
	std::uint32_t gen=1,now=100;
	ManagerWriteTarget t{gen,1,1,ManagerWriteKind::Save};
	CHECK(!f.physical(1,gen,now)); CHECK(f.reserve(t,gen,now)); CHECK(!f.physical(1,gen,now));
	CHECK(!f.beginWrite(t,true,gen,now)); CHECK(!f.reserve(t,gen,now));
	++t.target; CHECK(f.reserve(t,gen,now)); CHECK(f.physical(2,gen,now));
	auto other=t; ++other.channel; CHECK(!f.beginWrite(other,true,gen,now)); CHECK(!f.beginWrite(t,true,gen,now));
	++t.target; CHECK(f.reserve(t,gen,now)); CHECK(f.physical(3,gen,now));
	auto id=f.beginWrite(t,true,gen,now); CHECK(id && !f.beginFido() && !f.beginWrite(t,true,gen,now));
	CHECK(f.canContinue(id,gen,now) && !f.finishWrite(id+1));
	++gen; CHECK(!f.canContinue(id,gen,now) && !f.beginFido()); CHECK(f.finishWrite(id));
	t.generation=gen; ++t.target; CHECK(f.reserve(t,gen,now)); CHECK(f.physical(4,gen,now));
	auto fid=f.beginFido(); CHECK(fid && !f.beginWrite(t,true,gen,now) && !f.physical(5,gen,now)); CHECK(!f.finishFido(fid+1)); CHECK(f.finishFido(fid));
	CHECK(!f.beginWrite(t,true,gen,now)); ++t.target; CHECK(f.reserve(t,gen,now)); CHECK(!f.physical(5,gen,now)); CHECK(f.physical(6,gen,now));
	now+=30000; CHECK(!f.beginWrite(t,true,gen,now));
	++t.target; CHECK(f.reserve(t,gen,now)); CHECK(f.physical(7,gen,now)); --now; CHECK(!f.beginWrite(t,true,gen,now));
	++t.target; CHECK(f.reserve(t,gen,now)); id=f.beginWrite(t,false,gen,now); CHECK(id && f.canContinue(id,gen,now)); f.invalidate(); CHECK(!f.canContinue(id,gen,now) && !f.beginFido()); CHECK(f.finishWrite(id));
	CHECK(!f.beginWrite(t,false,gen,now)); ++t.target; t.kind=static_cast<ManagerWriteKind>(255); CHECK(!f.beginWrite(t,false,gen,now));
}
void testWrap(){
	ManagerWriteFence f; ManagerWriteTarget t{1,1,1,ManagerWriteKind::Apply}; std::uint32_t now=0xfffffff0u;
	CHECK(f.reserve(t,1,now)); now+=32; CHECK(f.physical(1,1,now)); auto id=f.beginWrite(t,true,1,now); CHECK(id && f.canContinue(id,1,now)); now+=29968; CHECK(!f.canContinue(id,1,now) && !f.beginFido()); CHECK(f.finishWrite(id));
}
int main(){ testFence(); testWrap(); std::cout<<"manager write fence tests PASS\n"; }
