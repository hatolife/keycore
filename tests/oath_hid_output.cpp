#include "hid_output.hpp"
#include <cstdlib>
#include <iostream>
#include <vector>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
struct Port {
	std::uint64_t session=1,serial=0,waiting=0; bool held=false,ready=true,fail=false,finished=false,success=false;
	OathHidCompletion state=OathHidCompletion::Pending; std::vector<unsigned> reports;
	bool acquire(std::uint64_t id){ if(held || !ready || id!=session){ return false; } held=true; finished=false; return true; }
	bool live(std::uint64_t id){ return held && ready && id==session; }
	std::uint64_t submit(std::uint64_t id,std::uint8_t usage){ CHECK(live(id) && !waiting); if(fail){ return 0; } reports.push_back(usage); state=OathHidCompletion::Pending; waiting=++serial; return waiting; }
	OathHidCompletion completion(std::uint64_t id,std::uint64_t ticket){ CHECK(live(id) && waiting==ticket); if(state!=OathHidCompletion::Pending){ waiting=0; } return state; }
	void finish(std::uint64_t,bool ok){ CHECK(held); held=false; waiting=0; finished=true; success=ok; }
};
int main(){
	Port port; OathHidSender<Port> sender(port); bool allowed=true; const auto guard=[&](){ return allowed; }; const std::uint8_t digits[]={'0','0','1','2','3','9'};
	CHECK(!sender.start(0,0,digits,6,guard)); CHECK(!sender.start(1,0,digits,5,guard)); const std::uint8_t bad[]={'0','0','1','2','3','x'}; CHECK(!sender.start(1,0,bad,6,guard));
	CHECK(sender.start(1,10,digits,6,guard)); CHECK(!sender.start(1,10,digits,6,guard)); CHECK(sender.tick(11,guard)==OathHidResult::Pending && port.reports.size()==1);
	CHECK(sender.tick(12,guard)==OathHidResult::Pending && port.reports.size()==1);
	for(unsigned i=0;i<12;++i){ port.state=OathHidCompletion::Delivered; sender.tick(13+i,guard); }
	CHECK(sender.result()==OathHidResult::Sent && port.finished && port.success && !port.held);
	CHECK((port.reports==std::vector<unsigned>{0x27,0,0x27,0,0x1e,0,0x1f,0,0x20,0,0x26,0}));
	CHECK(sender.start(1,100,digits,6,guard)); CHECK(sender.tick(101,guard)==OathHidResult::Pending); allowed=false; CHECK(sender.tick(102,guard)==OathHidResult::Aborted && !port.success); allowed=true;
	CHECK(sender.start(1,200,digits,6,guard)); sender.tick(201,guard); port.state=OathHidCompletion::Failed; CHECK(sender.tick(202,guard)==OathHidResult::Aborted);
	CHECK(sender.start(1,300,digits,6,guard)); port.fail=true; CHECK(sender.tick(301,guard)==OathHidResult::Aborted); port.fail=false;
	CHECK(sender.start(1,400,digits,6,guard)); CHECK(sender.tick(5400,guard)==OathHidResult::Aborted);
	CHECK(sender.start(1,6000,digits,6,guard)); sender.tick(6001,guard); CHECK(sender.tick(6000,guard)==OathHidResult::Aborted);
	CHECK(sender.start(1,7000,digits,6,guard)); sender.tick(7001,guard); ++port.session; CHECK(sender.tick(7002,guard)==OathHidResult::Aborted);
	CHECK(sender.start(2,8000,digits,6,guard)); sender.cancel(); CHECK(!port.held && sender.result()==OathHidResult::Aborted);
	std::cout<<"OATH HID sender PASS\n";
}
