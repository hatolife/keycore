#include <usb_save_completion.hpp>
#include <array>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
void testCompletion(){
	UsbSaveCompletion c; const UsbControlEpoch e{1,2}, next{1,3}, disconnected{2,2}; const UsbControlRequest r{0xa1,1,0x0300,3,16};
	std::array<std::uint8_t,16> p{{1,9,2,0,7,0,0,0,8,0,0,0,1,0,0,0}};
	auto begin=[&](){ CHECK(c.begin(e,e,r,3,p.data(),p.size(),7,8)); };
	auto data=[&](){ c.transfer(e,0x80,true,16); };
	auto status=[&](){ c.transfer(e,0,true,0); };
	begin(); CHECK(!c.consume(e,7,8));
	begin(); data(); CHECK(!c.consume(e,7,8));
	begin(); CHECK(!c.consume(e,7,8)); data(); CHECK(!c.consume(e,7,8)); status(); CHECK(c.consume(e,7,8)); CHECK(!c.consume(e,7,8));
	begin(); data(); status(); CHECK(!c.consume(next,7,8));
	begin(); data(); status(); CHECK(!c.consume(disconnected,7,8));
	begin(); data(); status(); CHECK(!c.consume(e,7,9));
	begin(); data(); status(); CHECK(!c.consume(e,8,8));
	begin(); status(); data(); status(); CHECK(!c.consume(e,7,8));
	begin(); c.transfer(e,0x80,true,15); status(); CHECK(!c.consume(e,7,8));
	begin(); c.transfer(e,0x80,false,16); status(); CHECK(!c.consume(e,7,8));
	begin(); data(); c.transfer(e,0,false,0); CHECK(!c.consume(e,7,8));
	begin(); data(); c.transfer(e,0,true,1); CHECK(!c.consume(e,7,8));
	begin(); data(); data(); status(); CHECK(!c.consume(e,7,8));
	begin(); data(); status(); status(); CHECK(!c.consume(e,7,8));
	begin(); c.transfer(next,0x80,true,16); status(); CHECK(!c.consume(e,7,8));
	begin(); data(); c.transfer(disconnected,0,true,0); CHECK(!c.consume(e,7,8));
	begin(); c.transfer(e,0x81,true,16); data(); status(); CHECK(c.consume(e,7,8));
	begin(); data(); status(); c.reset(); CHECK(!c.consume(e,7,8));
	CHECK(!c.begin(e,next,r,3,p.data(),p.size(),7,8));
	CHECK(!c.begin(e,e,r,4,p.data(),p.size(),7,8));
	CHECK(!c.begin(e,e,r,0xff,p.data(),p.size(),7,8));
	CHECK(!c.begin(e,e,r,3,p.data(),15,7,8));
	CHECK(!c.begin(e,e,r,3,nullptr,16,7,8));
	CHECK(!c.begin(e,e,r,3,p.data(),16,7,9));
	CHECK(!c.begin(e,e,r,3,p.data(),16,8,8));
	CHECK(!c.begin(e,e,{0xa1,1,0x0301,3,16},3,p.data(),16,7,8));
	CHECK(!c.begin(e,e,{0xa1,1,0x0300,3,17},3,p.data(),16,7,8));
	CHECK(!c.begin(e,e,{0x21,1,0x0300,3,16},3,p.data(),16,7,8));
	CHECK(!c.begin(e,e,{0xa1,9,0x0300,3,16},3,p.data(),16,7,8));
	p[12]=2; CHECK(!c.begin(e,e,r,3,p.data(),16,7,8)); p[12]=1;
	p[1]=8; CHECK(!c.begin(e,e,r,3,p.data(),16,7,8)); p[1]=10;
	begin(); data(); status(); CHECK(c.consume(e,7,8));
}
int main(){ testCompletion(); std::cout<<"USB save completion tests PASS\n"; }
