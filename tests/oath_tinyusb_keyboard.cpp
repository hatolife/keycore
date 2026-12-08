#include <oath_tinyusb_keyboard.hpp>
#include <hid_keyboard_port.hpp>
#include <device/dcd.h>
#include <usb_transfer.hpp>
#include <cstdlib>
#include <iostream>
#include <vector>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
namespace {
std::uint8_t instance=2,mode=0;
constexpr std::uint8_t Endpoint=0x82;
std::uint64_t generation(){ return keycore_usb_oath_generation(); }
bool mounted=true,suspended=false,endpointReady=true,accepted=true,stampOnReject=false,queuedEvent=false;
std::uint64_t rejectedStamp=0;
std::vector<std::vector<std::uint8_t>> reports;
void reset(){ std::uint32_t g=0,s=0; keycore_usb_stamp_event(false,true,&g,&s); endpointReady=true; }
bool zero(const std::vector<std::uint8_t>& r){ for(auto b:r){ if(b){ return false; } } return true; }
void transfer(bool success,std::uint32_t size){ const auto stamp=keycore_usb_oath_stamp(Endpoint); CHECK(stamp && !keycore_usb_oath_stamp(Endpoint)); keycore_usb_oath_transfer(stamp,Endpoint,success,size); endpointReady=true; }
}
bool tud_task_event_ready(){ return queuedEvent; }
bool tud_mounted(){ return mounted; }
bool tud_suspended(){ return suspended; }
bool tud_hid_n_ready(std::uint8_t i){ CHECK(i==instance); return endpointReady; }
std::uint8_t tud_hid_n_get_protocol(std::uint8_t i){ CHECK(i==instance); return mode; }
bool tud_hid_n_report(std::uint8_t i,std::uint8_t report,const void* bytes,std::uint16_t n){
	CHECK(i==instance && !report && endpointReady && bytes && (n==8 || n==29));
	if(!accepted){ if(stampOnReject){ rejectedStamp=keycore_usb_oath_stamp(Endpoint); endpointReady=false; } return false; }
	const auto* p=static_cast<const std::uint8_t*>(bytes); reports.emplace_back(p,p+n); endpointReady=false; return true;
}
void testEpoch(){
	CHECK(OathUsbTransfer::nextGeneration(1)==2 && OathUsbTransfer::nextGeneration(UINT64_MAX-1)==UINT64_MAX && !OathUsbTransfer::nextGeneration(UINT64_MAX) && !OathUsbTransfer::nextGeneration(0));
	const auto check=[&](auto invalidate){ const auto before=generation(); const auto ticket=keycore_usb_oath_arm(Endpoint,8); CHECK(ticket); invalidate(); CHECK(generation()==before+1 && keycore_usb_oath_idle() && keycore_usb_oath_completion(ticket)==KEYCORE_USB_OATH_FAILED); };
	check([](){ tud_mount_cb(); }); check([](){ tud_umount_cb(); }); check([](){ tud_suspend_cb(false); }); check([](){ tud_resume_cb(); });
	for(auto event:{DCD_EVENT_BUS_RESET,DCD_EVENT_UNPLUGGED,DCD_EVENT_SUSPEND,DCD_EVENT_RESUME}){ check([&](){ tud_event_hook_cb(0,event,true); }); }
	check([](){ reset(); }); check([](){ keycore_usb_save_invalidate(); });
	const auto before=generation(); const auto ticket=keycore_usb_oath_arm(Endpoint,8); CHECK(ticket); tud_event_hook_cb(0,DCD_EVENT_SOF,true); CHECK(generation()==before && !keycore_usb_oath_idle()); CHECK(keycore_usb_oath_reject(ticket) && generation()==before);
}
void testBackend(){
	bool normalIdle=true; const auto session=[](){ return generation(); }; const auto idle=[&](){ return normalIdle; };
	OathTinyUsbKeyboard<decltype(session),decltype(idle)> backend(instance,Endpoint,session,idle);
	OathKeyboardPort<true,decltype(backend)> port(backend); OathHidSender<decltype(port)> sender(port);
	bool allowed=true; const auto permit=[&](){ return allowed; }; const std::uint8_t digits[]={'0','1','2','3','4','5'};
	// 転送開始直前のUSB世代・プロトコル変化および未処理イベントを拒否する。
	std::uint8_t bytes[8]{}; CHECK(!backend.submit(generation()+1,mode,bytes,sizeof(bytes)) && !backend.submit(generation(),1,bytes,sizeof(bytes)));
	queuedEvent=true; CHECK(!backend.ready() && !backend.submit(generation(),mode,bytes,sizeof(bytes)) && reports.empty() && keycore_usb_oath_idle()); queuedEvent=false;
	CHECK(!keycore_usb_oath_arm(0x80,8) && !keycore_usb_oath_arm(0x02,8) && !keycore_usb_oath_arm(Endpoint,7));
	mounted=false; CHECK(!backend.ready() && !sender.start(generation(),0,digits,6,permit)); mounted=true;
	CHECK(sender.start(generation(),0,digits,6,permit) && sender.tick(1,permit)==OathHidResult::Pending && reports.size()==1 && reports.back()[2]==0x27);
	CHECK(!keycore_usb_oath_stamp(0x81)); endpointReady=true; CHECK(sender.tick(2,permit)==OathHidResult::Pending && reports.size()==1); endpointReady=false;
	const auto stamp=keycore_usb_oath_stamp(Endpoint); CHECK(stamp); keycore_usb_oath_transfer(stamp+1,Endpoint,true,8); keycore_usb_oath_transfer(stamp,0x81,true,8);
	CHECK(sender.tick(3,permit)==OathHidResult::Pending && reports.size()==1); keycore_usb_oath_transfer(stamp,Endpoint,true,8); endpointReady=true;
	CHECK(sender.tick(4,permit)==OathHidResult::Pending && reports.size()==2 && zero(reports.back()));
	for(unsigned i=0;i<11;++i){ transfer(true,8); sender.tick(5+i,permit); } CHECK(sender.result()==OathHidResult::Sent && reports.size()==12 && !port.blocked());
	mode=1; CHECK(sender.start(generation(),30,digits,6,permit)); CHECK(sender.tick(31,permit)==OathHidResult::Pending && reports.back().size()==29);
	transfer(true,28); CHECK(sender.tick(32,permit)==OathHidResult::Aborted && port.blocked()); port.pollDrain(); CHECK(zero(reports.back()) && reports.back().size()==29);
	transfer(true,29); port.pollDrain(); CHECK(!port.blocked());
	CHECK(sender.start(generation(),40,digits,6,permit)); sender.tick(41,permit); const auto stale=keycore_usb_oath_stamp(Endpoint); CHECK(stale); reset();
	suspended=true; CHECK(sender.tick(42,permit)==OathHidResult::Aborted && port.blocked()); const auto count=reports.size(); port.pollDrain(); CHECK(port.blocked() && reports.size()==count);
	suspended=false; mode=0; port.pollDrain(); CHECK(port.blocked() && reports.size()==count+1 && zero(reports.back()) && reports.back().size()==8);
	keycore_usb_oath_transfer(stale,Endpoint,true,29); port.pollDrain(); CHECK(port.blocked() && !endpointReady);
	transfer(true,8); port.pollDrain(); CHECK(!port.blocked()); mode=1;
	CHECK(sender.start(generation(),43,digits,6,permit)); sender.tick(44,permit);
	keycore_usb_oath_transfer(stale,Endpoint,true,29); CHECK(sender.tick(45,permit)==OathHidResult::Pending && !endpointReady);
	transfer(false,0); CHECK(sender.tick(46,permit)==OathHidResult::Aborted && port.blocked()); port.pollDrain(); CHECK(zero(reports.back())); transfer(true,29); port.pollDrain(); CHECK(!port.blocked());
	accepted=false; CHECK(sender.start(generation(),50,digits,6,permit)); CHECK(sender.tick(51,permit)==OathHidResult::Aborted && keycore_usb_oath_idle()); port.pollDrain(); CHECK(!port.blocked());
	stampOnReject=true; CHECK(sender.start(generation(),60,digits,6,permit)); CHECK(sender.tick(61,permit)==OathHidResult::Pending && rejectedStamp); CHECK(!keycore_usb_oath_idle());
	keycore_usb_oath_transfer(rejectedStamp,Endpoint,true,29); endpointReady=true; CHECK(sender.tick(62,permit)==OathHidResult::Aborted && port.blocked()); accepted=true; port.pollDrain(); CHECK(zero(reports.back())); transfer(true,29); port.pollDrain(); CHECK(!port.blocked());
}
int main(){ testEpoch(); testBackend(); std::cout<<"OATH TinyUSB keyboard PASS\n"; }
