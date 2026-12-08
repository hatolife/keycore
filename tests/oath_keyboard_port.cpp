#include "hid_keyboard_port.hpp"
#include <cstdlib>
#include <iostream>
#include <vector>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
struct Backend {
	std::uint64_t generation=1,serial=0,pending=0; std::uint8_t mode=0; bool idle=true,accept=true;
	OathHidCompletion state=OathHidCompletion::Pending; std::vector<std::vector<std::uint8_t>> reports;
	std::uint64_t session() const{ return generation; }
	std::uint8_t protocol() const{ return mode; }
	bool normalIdle() const{ return idle; }
	bool ready() const{ return !pending; }
	std::uint64_t submit(std::uint64_t expected,std::uint8_t protocol,const std::uint8_t* bytes,std::size_t size){ CHECK(ready() && expected==generation && protocol==mode); if(!accept){ return 0; } reports.emplace_back(bytes,bytes+size); state=OathHidCompletion::Pending; pending=++serial; return pending; }
	OathHidCompletion completion(std::uint64_t ticket){ CHECK(ticket==pending); if(state!=OathHidCompletion::Pending){ pending=0; } return state; }
	void reset(){ ++generation; pending=0; }
};
bool zero(const std::vector<std::uint8_t>& bytes){ for(auto b:bytes){ if(b){ return false; } } return true; }
int main(){
	Backend backend; OathKeyboardPort<true,Backend> port(backend); OathHidSender<decltype(port)> sender(port); bool permit=true; const auto guard=[&](){ return permit; }; const std::uint8_t digits[]={'0','1','2','3','4','5'};
	CHECK(sender.start(1,0,digits,6,guard) && port.blocked()); sender.tick(1,guard); CHECK(backend.reports.back().size()==8 && backend.reports.back()[2]==0x27);
	permit=false; CHECK(sender.tick(2,guard)==OathHidResult::Aborted && port.blocked()); port.pollDrain(); CHECK(backend.reports.size()==1 && port.blocked());
	backend.state=OathHidCompletion::Delivered; backend.idle=false; port.pollDrain(); CHECK(backend.reports.size()==2 && zero(backend.reports.back()) && port.blocked());
	backend.state=OathHidCompletion::Delivered; port.pollDrain(); CHECK(!port.blocked());
	permit=true; backend.idle=true; backend.mode=1; CHECK(sender.start(1,10,digits,6,guard)); sender.tick(11,guard); CHECK(backend.reports.back().size()==29 && backend.reports.back()[1+0x27/8]==0x80);
	for(unsigned i=0;i<12;++i){ backend.state=OathHidCompletion::Delivered; sender.tick(12+i,guard); } CHECK(sender.result()==OathHidResult::Sent && !port.blocked() && zero(backend.reports.back()));
	CHECK(sender.start(1,30,digits,6,guard)); sender.tick(31,guard); backend.mode=0; CHECK(sender.tick(32,guard)==OathHidResult::Aborted && port.blocked()); backend.state=OathHidCompletion::Delivered; port.pollDrain(); CHECK(backend.reports.back().size()==8 && zero(backend.reports.back())); backend.state=OathHidCompletion::Delivered; port.pollDrain(); CHECK(!port.blocked());
	CHECK(sender.start(1,40,digits,6,guard)); sender.tick(41,guard); backend.state=OathHidCompletion::Failed; CHECK(sender.tick(42,guard)==OathHidResult::Aborted); backend.accept=false; port.pollDrain(); CHECK(port.blocked() && !backend.pending); backend.accept=true; port.pollDrain(); CHECK(backend.pending && zero(backend.reports.back())); backend.reset(); const auto count=backend.reports.size(); port.pollDrain(); CHECK(port.blocked() && backend.reports.size()==count+1 && zero(backend.reports.back()));
	CHECK(!sender.start(2,49,digits,6,guard)); backend.state=OathHidCompletion::Delivered; port.pollDrain(); CHECK(!port.blocked());
	CHECK(!sender.start(1,50,digits,6,guard)); backend.mode=1; OathKeyboardPort<false,Backend> boot(backend); CHECK(boot.acquire(2)); const auto ticket=boot.submit(2,0x27); CHECK(ticket && backend.reports.back().size()==8 && backend.reports.back()[2]==0x27); CHECK(boot.completion(2,ticket+1)==OathHidCompletion::Failed); boot.finish(2,false); backend.reset(); const auto before=backend.reports.size(); backend.generation=0; boot.pollDrain(); CHECK(boot.blocked() && backend.reports.size()==before);
	backend.generation=3; boot.pollDrain(); CHECK(boot.blocked() && backend.reports.size()==before+1 && zero(backend.reports.back()) && backend.reports.back().size()==8);
	backend.reset(); boot.pollDrain(); CHECK(boot.blocked() && backend.reports.size()==before+2 && zero(backend.reports.back()));
	backend.state=OathHidCompletion::Delivered; boot.pollDrain(); CHECK(!boot.blocked());
	std::cout<<"OATH keyboard port PASS\n";
}
