#include <usb_save_events.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
void testSet(){
	UsbSaveEvents events; const UsbControlRequest req{0x21,9,0x0300,3,16};
	auto start=[&](UsbControlRequest r){ auto e=events.observe(true,false); events.setup(e,r); return e; };
	auto finish=[&](UsbControlEpoch e){ events.traffic(true); events.transfer(e,0,true,16); events.traffic(true); events.transfer(e,0x80,true,0); };
	auto e=start(req); finish(e); CHECK(events.consumeSet(3,16) && !events.consumeSet(3,16));
	e=start(req); CHECK(!events.consumeSet(3,16)); finish(e); CHECK(!events.consumeSet(3,16));
	e=start(req); events.transfer(e,0,true,16); CHECK(!events.consumeSet(3,16)); events.transfer(e,0x80,true,0); CHECK(!events.consumeSet(3,16));
	for(unsigned bytes=0;bytes<=17;++bytes){ if(bytes==16){ continue; } e=start(req); events.transfer(e,0,true,bytes); events.transfer(e,0x80,true,0); CHECK(!events.consumeSet(3,16)); }
	e=start(req); events.transfer(e,0,false,16); events.transfer(e,0x80,true,0); CHECK(!events.consumeSet(3,16));
	e=start(req); events.transfer(e,0,true,16); events.transfer(e,0x80,false,0); CHECK(!events.consumeSet(3,16));
	e=start(req); events.transfer(e,0,true,16); events.transfer(e,0x80,true,1); CHECK(!events.consumeSet(3,16));
	e=start(req); events.transfer(e,0x80,true,0); events.transfer(e,0,true,16); CHECK(!events.consumeSet(3,16));
	e=start(req); finish(e); CHECK(!events.consumeSet(2,16) && !events.consumeSet(3,16));
	e=start(req); finish(e); CHECK(!events.consumeSet(3,15) && !events.consumeSet(3,16));
	e=start(req); finish(e); events.observe(true,false); CHECK(!events.consumeSet(3,16));
	e=start(req); finish(e); events.observe(false,true); CHECK(!events.consumeSet(3,16));
	e=start(req); finish(e); events.traffic(false); CHECK(!events.consumeSet(3,16));
	e=start(req); finish(e); events.transfer(e,0x80,true,0); CHECK(!events.consumeSet(3,16));
	const UsbControlRequest wrong[]={{0xa1,9,0x0300,3,16},{0x21,1,0x0300,3,16},{0x21,9,0x0301,3,16},{0x21,9,0x0200,3,16},{0x21,9,0x0300,0x103,16},{0x21,9,0x0300,0xff,16},{0x21,9,0x0300,3,15}};
	for(auto r:wrong){ e=start(r); finish(e); CHECK(!events.consumeSet(3,16)); }
	e=start(req); auto newer=events.observe(true,false); events.setup(e,req); finish(e); CHECK(!events.consumeSet(3,16)); events.setup(newer,req); finish(e); CHECK(!events.consumeSet(3,16));
}
void testGet(){
	UsbSaveEvents events; auto e=events.observe(true,false); events.setup(e,{0xa1,1,0x0300,3,16});
	const std::uint8_t response[16]={1,9,0,0,7,0,0,0,8,0,0,0,1,0,0,0};
	CHECK(events.response(3,response,16,7,8)); events.transfer(e,0x80,true,16); events.transfer(e,0,true,0);
	CHECK(!events.consumeSet(3,16)); CHECK(events.consume(7,8) && events.permitted(7,8)); events.observe(true,false); CHECK(!events.permitted(7,8));
}
int main(){ testSet(); testGet(); std::cout<<"USB SET completion PASS\n"; }
