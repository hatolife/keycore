#include <rp2040_layout.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
void testLayout(){
	const Rp2040LayoutEvidence valid{0x200000,0x10000000,0x100fe000,0x100fe000,0x10100000,0x10100000,0x10200000,0x10100000,0x10101000};
	FlashLayout out{}; CHECK(rp2040ReservedLayout(valid,1280,out)); CHECK(out.slots[0].begin==0xfe000 && out.slots[1].end==0x100000 && out.valid(valid.capacity,1280));
	auto fail=[&](Rp2040LayoutEvidence e,std::size_t size=1280){ CHECK(rp2040ReservedLayout(valid,1280,out)); CHECK(!rp2040ReservedLayout(e,size,out)); CHECK(!out.valid(valid.capacity,1280)); };
	auto e=valid; e.capacity=0x400000; fail(e); e=valid; e.capacity=0; fail(e); e=valid; e.binaryStart=0; fail(e); e=valid; ++e.binaryEnd; fail(e); e=valid; e.binaryEnd=e.binaryStart; fail(e);
	e=valid; e.reservedStart=0; fail(e); e=valid; --e.reservedEnd; fail(e); e=valid; --e.authStart; fail(e); e=valid; ++e.authEnd; fail(e); e=valid; e.markerStart=0; fail(e); e=valid; --e.markerEnd; fail(e);
	fail(valid,0); fail(valid,4097); fail(valid,1279); CHECK(rp2040ReservedLayout(valid,4096,out));
}
int main(){ testLayout(); std::cout<<"RP2040 reserved layout tests PASS\n"; }
