#include <usb_save_events.hpp>
#include <array>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
void testEvents(){
	UsbSaveEvents events; const UsbControlRequest req{0xa1,1,0x0300,3,16}; const std::array<std::uint8_t,16> p{{1,9,2,0,7,0,0,0,8,0,0,0,1,0,0,0}};
	auto response=[&](){ return events.response(3,p.data(),p.size(),7,8); };
	auto start=[&](){ const auto e=events.observe(true,false); events.setup(e,req); CHECK(response()); return e; };
	auto finish=[&](UsbControlEpoch e){ events.transfer(e,0x80,true,16); events.transfer(e,0,true,0); };
	CHECK(!response());
	auto e=start(); CHECK(!response()); finish(e); CHECK(events.consume(7,8)); CHECK(!events.consume(7,8));
	e=start(); const auto later=events.observe(true,false); finish(e); CHECK(!events.consume(7,8));
	events.setup(e,req); CHECK(!response()); events.setup(later,req); CHECK(response()); finish(e); CHECK(!events.consume(7,8)); finish(later); CHECK(events.consume(7,8));
	e=start(); events.transfer(e,0x80,true,16); events.observe(false,true); events.transfer(e,0,true,0); CHECK(!events.consume(7,8));
	e=start(); finish(e); events.observe(true,false); CHECK(!events.consume(7,8));
	e=start(); finish(e); events.observe(false,true); CHECK(!events.consume(7,8));
	e=events.observe(true,false); events.setup(e,req); events.observe(true,false); CHECK(!response());
	e=events.observe(true,false); events.setup(e,req); events.observe(false,true); CHECK(!response());
	e=start(); events.transfer(e,0x80,false,16); events.transfer(e,0,true,0); CHECK(!events.consume(7,8));
	e=start(); CHECK(events.observe(false,false)==e); finish(e); CHECK(events.consume(7,8));
	CHECK(events.permitted(7,8) && !events.permitted(7,9) && !events.permitted(8,8));
	events.observe(false,false); CHECK(events.permitted(7,8)); events.observe(true,false); CHECK(!events.permitted(7,8));
	e=start(); finish(e); CHECK(events.consume(7,8)); events.observe(false,true); CHECK(!events.permitted(7,8));
	e=start(); finish(e); CHECK(events.consume(7,8)); events.traffic(true); CHECK(!events.permitted(7,8));
	e=start(); finish(e); events.traffic(false); CHECK(!events.consume(7,8));
	e=start(); events.traffic(false); finish(e); CHECK(!events.consume(7,8));
	e=start(); events.traffic(true); finish(e); CHECK(events.consume(7,8)); events.revoke(); CHECK(!events.permitted(7,8));
	e=start(); finish(e); CHECK(events.consume(7,8)); events.transfer(e,0,true,0); CHECK(!events.permitted(7,8));
}
int main(){ testEvents(); std::cout<<"USB save event tests PASS\n"; }
