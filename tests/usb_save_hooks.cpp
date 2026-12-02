#include "usb_save_hooks.h"
#include <array>
#include <cstdlib>
#include <iostream>
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
void testHooks(){
	const std::array<uint8_t,16> p{{1,9,2,0,7,0,0,0,8,0,0,0,1,0,0,0}}; uint32_t g=0,s=0;
	auto start=[&](){ keycore_usb_stamp_event(true,false,&g,&s); keycore_usb_setup_event(g,s,0xa1,1,0x0300,3,16); CHECK(keycore_usb_save_response(3,p.data(),p.size(),7,8)); };
	auto finish=[&](){ keycore_usb_transfer_event(g,s,0x80,true,16); keycore_usb_transfer_event(g,s,0,true,0); };
	start(); finish(); CHECK(keycore_usb_save_consume(7,8)); CHECK(!keycore_usb_save_consume(7,8));
	start(); finish(); keycore_usb_save_invalidate(); CHECK(!keycore_usb_save_consume(7,8));
	start(); uint32_t nextGen=0,nextSetup=0; keycore_usb_stamp_event(true,false,&nextGen,&nextSetup); finish(); CHECK(!keycore_usb_save_consume(7,8));
	keycore_usb_setup_event(nextGen,nextSetup,0xa1,1,0x0300,3,16); CHECK(keycore_usb_save_response(3,p.data(),p.size(),7,8));
	finish(); CHECK(!keycore_usb_save_consume(7,8)); g=nextGen; s=nextSetup; finish(); CHECK(keycore_usb_save_consume(7,8));
	CHECK(keycore_usb_save_permitted(7,8) && !keycore_usb_save_permitted(7,9));
	keycore_usb_save_traffic(true); CHECK(!keycore_usb_save_permitted(7,8));
	start(); finish(); keycore_usb_save_traffic(false); CHECK(!keycore_usb_save_consume(7,8));
	start(); finish(); CHECK(keycore_usb_save_consume(7,8)); keycore_usb_save_revoke(); CHECK(!keycore_usb_save_permitted(7,8));
}
int main(){ testHooks(); std::cout<<"USB save hooks tests PASS\n"; }
