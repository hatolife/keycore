#include <history_bank_flash.hpp>
#include <cstdlib>
#include <iostream>
#include <vector>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
struct Device {
	FlashLayout old{0x200000,4096,256,{{0xfe000,0xff000},{0xff000,0x100000}},{0,0xfe000},{0x100000,0x200000},{0x100000,0x101000}};
	FlashLayout next{0x200000,4096,256,{{0xfa000,0xfc000},{0xfc000,0xfe000}},{0,0xfa000},{0x100000,0x200000},{0x100000,0x101000}};
	std::vector<std::uint8_t> data=std::vector<std::uint8_t>(0x200000,0xff);
	std::size_t actual=0x200000,writes=0;
	bool evidence=true,corrupt=false;
	std::size_t capacity() const{ return actual; }
	bool layouts(FlashLayout& a,FlashLayout& b){ a=old; b=next; return evidence; }
	bool read(std::size_t off,std::uint8_t* out,std::size_t n){ CHECK(off<=data.size() && n<=data.size()-off && n<=4096-off%4096); std::copy_n(data.begin()+off,n,out); return true; }
	bool erase(std::size_t off,std::size_t n){ CHECK(off>=0xfa000 && off+n<=0xfe000 && n==4096 && off%4096==0); ++writes; std::fill_n(data.begin()+off,n,0xff); if(corrupt){ data[off]=0; } return true; }
	bool program(std::size_t off,const std::uint8_t* in,std::size_t n){ CHECK(off>=0xfa000 && off+n<=0xfe000 && n==256 && off%256==0); ++writes; std::copy_n(in,n,data.begin()+off); if(corrupt){ data[off]^=1; } return true; }
};
void testFlash(){
	Device d; d.data[0xfe000]=7; d.data[0x100000]=9;
	const HistoryCapacityGeometry g{896,64,32,256,4096,16384};
	HistoryBankFlash<256,4096,Device> f(d,1280,8192,g,{0,8});
	std::array<std::uint8_t,256> p{},out{}; p.fill(5);
	auto old=f.legacy(); CHECK(old.read(0,0,out.data(),out.size()) && out[0]==7); CHECK(!old.read(0,1279,out.data(),2));
	CHECK(f.eraseSector(0,0) && f.eraseSector(0,4096) && f.program(0,0,p.data(),p.size()));
	CHECK(f.read(0,0,out.data(),out.size()) && out==p);
	std::array<std::uint8_t,8192> whole{}; CHECK(f.read(0,0,whole.data(),whole.size()) && whole[0]==5 && whole[4096]==0xff);
	const auto writes=d.writes;
	CHECK(!f.program(0,0,p.data(),p.size()) && !f.program(0,8192,p.data(),p.size()) && !f.eraseSector(2,0) && !f.eraseSector(0,1) && !f.eraseSector(0,8192));
	d.evidence=false; CHECK(!f.eraseSector(0,0) && !old.read(0,0,out.data(),out.size())); d.evidence=true;
	d.actual=0x400000; CHECK(!f.eraseSector(0,0)); d.actual=0x200000;
	const auto next=d.next; d.next.slots[1]={0xfe000,0x100000}; CHECK(!f.eraseSector(0,0)); d.next=next;
	d.next.auth.begin=0x110000; CHECK(!f.eraseSector(0,0)); d.next=next;
	std::swap(d.next.slots[0],d.next.slots[1]); CHECK(!f.eraseSector(0,0)); d.next=next;
	CHECK(d.writes==writes && d.data[0xfe000]==7 && d.data[0x100000]==9);
	d.corrupt=true; CHECK(!f.eraseSector(1,0)); d.corrupt=false; CHECK(f.eraseSector(1,0));
	d.corrupt=true; CHECK(!f.program(1,0,p.data(),p.size()));
	CHECK(d.data[0xfe000]==7 && d.data[0x100000]==9);
}
int main(){ testFlash(); std::cout<<"history bank flash tests PASS\n"; }
