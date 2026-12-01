#include <flash_region.hpp>
#include <array>
#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <limits>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
struct Flash {
	std::array<std::uint8_t,1024> bytes{};
	std::size_t size=bytes.size(), calls=0;
	std::size_t capacity() const{ return size; }
	bool read(std::size_t off,std::uint8_t* p,std::size_t n){ ++calls; CHECK(off<=bytes.size() && n<=bytes.size()-off); std::copy_n(bytes.begin()+off,n,p); return true; }
	bool erase(std::size_t off,std::size_t n){ ++calls; CHECK(off<=bytes.size() && n<=bytes.size()-off); std::fill_n(bytes.begin()+off,n,0xff); return true; }
	bool program(std::size_t off,const std::uint8_t* p,std::size_t n){ ++calls; CHECK(off<=bytes.size() && n<=bytes.size()-off); for(std::size_t i=0;i<n;++i){ bytes[off+i]&=p[i]; } return true; }
};
void testBounds(){
	Flash f; FlashLayout layout{1024,64,16,{{384,448},{448,512}},{0,384},{512,1024},{512,576}};
	BoundedFlash<Flash> b(f,layout,48); std::array<std::uint8_t,16> data{},out{};
	CHECK(layout.valid(1024,48)); CHECK(b.erase(0)); CHECK(b.program(0,32,data.data(),16)); CHECK(b.read(0,32,out.data(),16)); CHECK(out==data); CHECK(f.bytes[383]==0 && f.bytes[384]==0xff && f.bytes[447]==0xff && f.bytes[448]==0);
	const auto calls=f.calls; CHECK(!b.erase(2)); CHECK(!b.program(0,48,data.data(),16)); CHECK(!b.program(0,1,data.data(),16)); CHECK(!b.program(0,0,data.data(),15)); CHECK(!b.read(0,std::numeric_limits<std::size_t>::max(),out.data(),16)); CHECK(!b.read(0,47,out.data(),16)); CHECK(!b.read(0,0,nullptr,16));
	f.size=512; CHECK(!b.erase(1)); f.size=1024;
	auto invalid=[&](FlashLayout l){ BoundedFlash<Flash> x(f,l,48); CHECK(!x.erase(0)); CHECK(!x.program(1,0,data.data(),16)); };
	auto l=layout; l.firmware.end=385; invalid(l); l=layout; l.auth.begin=448; invalid(l); l=layout; l.marker={384,448}; invalid(l); l=layout; l.slots[1]=l.slots[0]; invalid(l); l=layout; l.slots[1].begin=449; invalid(l); l=layout; l.page=0; invalid(l); l=layout; l.sector=0; invalid(l); l=layout; l.slots[0]={448,384}; invalid(l); l=layout; l.slots[0].end=2048; invalid(l); CHECK(f.calls==calls);
	BoundedFlash<Flash> tooBig(f,layout,80); CHECK(!tooBig.erase(0)); CHECK(f.calls==calls);
	FlashLayout pico{0x200000,4096,256,{{0xfe000,0xff000},{0xff000,0x100000}},{0,0xfe000},{0x100000,0x200000},{0x100000,0x101000}};
	CHECK(pico.valid(0x200000,1280)); CHECK(!pico.valid(0x400000,1280)); ++pico.firmware.end; CHECK(!pico.valid(0x200000,1280));
}
int main(){ testBounds(); std::cout<<"flash region tests PASS\n"; }
