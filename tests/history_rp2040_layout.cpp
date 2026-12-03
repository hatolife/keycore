#include <history_rp2040_layout.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
void testLayout(){
	const Rp2040LayoutEvidence e{0x200000,0x10000000,0x100fa000,0x100fa000,0x10100000,0x10100000,0x10200000,0x10100000,0x10101000};
	FlashLayout old{},next{},other{};
	CHECK(rp2040HistoryLayout(e,old,next)); CHECK(!rp2040ReservedLayout(e,1280,other));
	const HistoryCapacityGeometry g{896,64,32,256,4096,16384};
	CHECK(planHistoryMigration(old,next,e.capacity,1280,g,0,8).status==HistoryMigrationStatus::Ready);
	CHECK(old.slots[0].begin==0xfe000 && old.slots[1].end==0x100000 && next.slots[0].begin==0xfa000 && next.slots[1].end==0xfe000);
	auto invalid=e; invalid.reservedStart=0x100fe000; CHECK(!rp2040HistoryLayout(invalid,old,next)); CHECK(!old.capacity && !next.capacity); CHECK(rp2040ReservedLayout(invalid,1280,other));
	invalid=e; ++invalid.binaryEnd; CHECK(!rp2040HistoryLayout(invalid,old,next));
	invalid=e; invalid.capacity=0x400000; CHECK(!rp2040HistoryLayout(invalid,old,next));
	invalid=e; --invalid.authStart; CHECK(!rp2040HistoryLayout(invalid,old,next));
	invalid=e; ++invalid.markerEnd; CHECK(!rp2040HistoryLayout(invalid,old,next));
	invalid=e; --invalid.reservedEnd; CHECK(!rp2040HistoryLayout(invalid,old,next));
}
void testLayout48(){
	const Rp2040LayoutEvidence e{0x200000,0x10000000,0x100f4000,0x100f4000,0x10100000,0x10100000,0x10200000,0x10100000,0x10101000};
	FlashLayout old{},next{},other{};
	CHECK(rp2040History48Layout(e,old,next));
	CHECK(old.slots[0].begin==0xfe000 && old.slots[1].end==0x100000 && next.slots[0].begin==0xf4000 && next.slots[0].end==0xf9000 && next.slots[1].begin==0xf9000 && next.slots[1].end==0xfe000);
	const HistoryCapacityGeometry g{1952,64,32,256,4096,40960};
	const auto p=planHistoryMigration(old,next,e.capacity,1280,g,0,10);
	CHECK(p.status==HistoryMigrationStatus::Ready && p.simultaneousBytes==49152 && p.targetBytes==40960);
	CHECK(planHistoryMigration(old,next,e.capacity,1280,g,0,11).status==HistoryMigrationStatus::CapacityExceeded);
	CHECK(!rp2040HistoryLayout(e,old,next) && !old.capacity && !next.capacity);
	CHECK(!rp2040ReservedLayout(e,1280,other));
	auto invalid=e; invalid.reservedStart=0x100fa000; CHECK(!rp2040History48Layout(invalid,old,next));
	invalid=e; invalid.reservedStart=0x100fe000; CHECK(!rp2040History48Layout(invalid,old,next));
	invalid=e; ++invalid.binaryEnd; CHECK(!rp2040History48Layout(invalid,old,next));
	invalid=e; invalid.capacity=0x400000; CHECK(!rp2040History48Layout(invalid,old,next));
	invalid=e; --invalid.authStart; CHECK(!rp2040History48Layout(invalid,old,next));
	invalid=e; ++invalid.markerEnd; CHECK(!rp2040History48Layout(invalid,old,next));
	invalid=e; --invalid.reservedEnd; CHECK(!rp2040History48Layout(invalid,old,next));
}
int main(){ testLayout(); testLayout48(); std::cout<<"history RP2040 layout tests PASS\n"; }
