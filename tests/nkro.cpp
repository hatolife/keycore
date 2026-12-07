#include <nkro.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
void testReport(){
	Hid hid; CHECK(nkroReport(hid)==NkroReport{});
	for(unsigned u=4;u<0xe0;++u){ hid.apply(key(static_cast<std::uint8_t>(u)),true); }
	hid.apply(key(4,0x81),true); hid.apply(key(0,0x80),true);
	auto r=nkroReport(hid); CHECK(r[0]==0x81 && r[1]==0xf0);
	for(std::size_t i=2;i<r.size();++i){ CHECK(r[i]==0xff); }
	const auto boot=bootKeyboardReport(hid); CHECK(boot[0]==0x81 && boot[1]==0);
	for(std::size_t i=2;i<boot.size();++i){ CHECK(boot[i]==1); }
	hid.apply(key(4,0x81),false); CHECK(nkroReport(hid)[0]==0x80 && nkroReport(hid)[1]==0xf0);
	hid.apply(key(0,0x80),false);
	for(unsigned u=4;u<0xe0;++u){ hid.apply(key(static_cast<std::uint8_t>(u)),false); }
	CHECK(nkroReport(hid)==NkroReport{});
	hid.apply(key(1),true); hid.apply(key(0xe0),true); CHECK(nkroReport(hid)==NkroReport{});
}
int main(){ testReport(); }
