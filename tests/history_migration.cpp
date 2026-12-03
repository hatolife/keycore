#include <history_migration.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using S=HistoryMigrationStatus;
void testMigration(){
	const FlashLayout old{0x200000,4096,256,{{0xfe000,0xff000},{0xff000,0x100000}},{0,0xfe000},{0x100000,0x200000},{0x100000,0x101000}};
	const FlashLayout next{0x200000,4096,256,{{0xfa000,0xfc000},{0xfc000,0xfe000}},{0,0xfa000},{0x100000,0x200000},{0x100000,0x101000}};
	const HistoryCapacityGeometry g{896,64,32,256,4096,16384};
	auto plan=[&](FlashLayout target,HistoryCapacityGeometry geometry,std::uint32_t history=3,std::uint32_t profiles=3){ return planHistoryMigration(old,target,0x200000,1280,geometry,history,profiles); };
	const auto p=plan(next,g);
	CHECK(p.status==S::Ready && p.legacyBytes==8192 && p.targetBytes==16384 && p.simultaneousBytes==24576 && p.estimate.requiredBytes==16384);
	CHECK(plan(next,g,10,3).status==S::CapacityExceeded);
	CHECK(plan(next,g,3,0).status==S::Invalid);
	CHECK(plan(next,g,0xffffffffu,3).status==S::CapacityExceeded);
	auto small=next; small.slots[0]={0xfc000,0xfd000}; small.slots[1]={0xfd000,0xfe000};
	auto smallGeometry=g; smallGeometry.reservedBytes=8192;
	CHECK(plan(small,smallGeometry).status==S::CapacityExceeded);
	CHECK(plan(small,smallGeometry,1,1).status==S::Ready);
	CHECK(plan(next,smallGeometry).status==S::Invalid);
	auto invalid=next; invalid.slots[1]={0xfe000,0x100000};
	CHECK(plan(invalid,g).status==S::Overlap);
	invalid=next; invalid.slots[1]={0x100000,0x102000}; CHECK(plan(invalid,g).status==S::Invalid);
	invalid=next; invalid.slots[1]={0xfb000,0xfd000}; CHECK(plan(invalid,g).status==S::Invalid);
	invalid=next; invalid.slots[1]={0xfc001,0xfe001}; CHECK(plan(invalid,g).status==S::Invalid);
	invalid=next; invalid.slots[1]={0xfc000,0xfd000}; CHECK(plan(invalid,g).status==S::Invalid);
	invalid=next; invalid.slots[0]={0xf8000,0xfa000}; CHECK(plan(invalid,g).status==S::Invalid);
	invalid=next; invalid.auth.begin=0x110000; CHECK(plan(invalid,g).status==S::Invalid);
	invalid=next; invalid.marker.end=0x102000; CHECK(plan(invalid,g).status==S::Invalid);
	invalid=next; invalid.firmware.end=0xff000; CHECK(plan(invalid,g).status==S::Invalid);
	invalid=next; invalid.page=128; CHECK(plan(invalid,g).status==S::Invalid);
	CHECK(planHistoryMigration(old,next,0x400000,1280,g,3,3).status==S::Invalid);
	CHECK(planHistoryMigration(old,next,0x200000,8192,g,3,3).status==S::Invalid);
}
int main(){ testMigration(); std::cout<<"history migration tests PASS\n"; }
