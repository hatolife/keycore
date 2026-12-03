#include <save_transfer_gate.hpp>
#include <save_hid_completion.hpp>
#include <usb_save_events.hpp>
#include <array>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using Packet=std::array<std::uint8_t,16>;
Packet pending(std::uint8_t token){ Packet p{}; p[0]=1; p[1]=10; p[4]=7; p[8]=token; p[12]=1; return p; }
struct Fixture {
	UsbSaveEvents events;
	SaveTransferGate<UsbSaveEvents> gate{events,7};
	std::uint32_t session=1,token=2;
	unsigned steps=0,writes=0;
	UsbControlEpoch response(){
		const auto stamp=events.observe(true,false); events.setup(stamp,{0xa1,1,0x0300,3,16}); const auto p=pending(static_cast<std::uint8_t>(token));
		CHECK(gate.response(3,p.data(),p.size(),session,token)); return stamp;
	}
	void finish(UsbControlEpoch stamp){ events.transfer(stamp,0x80,true,16); events.transfer(stamp,0,true,0); }
	template<class Guard> bool run(bool ready,Guard guard){ return gate.executeChecked(session,token,ready,[&](){ return token; },guard,[&](auto checked){ ++steps; if(checked()){ ++writes; } }); }
};
void testGate(){
	Fixture f; auto guard=[](std::uint32_t token){ return token==2; };
	CHECK(!f.run(true,guard)); const auto s=f.response(); CHECK(!f.run(true,guard));
	f.events.transfer(s,0x80,true,16); CHECK(!f.run(true,guard)); f.events.transfer(s,0,true,0);
	CHECK(!f.run(false,guard) && f.steps==0); CHECK(f.run(true,guard) && f.steps==1 && f.writes==1);
	CHECK(!f.events.permitted(7,2) && !f.run(true,guard));
	f.finish(f.response()); CHECK(f.run(true,guard) && f.steps==2 && f.writes==2);
	f.finish(f.response()); f.events.observe(true,false); CHECK(!f.run(true,guard));
	f.finish(f.response()); CHECK(f.run(true,[&](std::uint32_t){ f.events.observe(true,false); return true; }) && f.writes==2);
	f.finish(f.response()); CHECK(f.run(true,[&](std::uint32_t){ ++f.token; return true; }) && f.writes==2); --f.token;
	f.finish(f.response()); ++f.session; CHECK(!f.run(true,guard)); --f.session; CHECK(!f.run(true,guard));
	f.finish(f.response()); f.gate.reset(); CHECK(!f.run(true,guard));
	f.finish(f.response()); CHECK(f.gate.take(f.session,f.token,true) && f.events.permitted(7,2)); f.gate.reset(); CHECK(!f.events.permitted(7,2));
}
// 既存の同期・分割HIDアダプターの委譲も確認する。設定処理本体は模擬する。
struct Feature {
	bool pendingResponse=false;
	std::uint32_t receipt=0;
	unsigned writes=0;
	void reset(){ pendingResponse=false; receipt=0; }
	void tick(std::uint32_t,std::uint32_t,bool allowed,bool idle,bool){ if(!allowed || !idle){ reset(); } }
	bool set(const std::uint8_t*,std::size_t,std::uint32_t,std::uint32_t,bool,bool){ pendingResponse=true; receipt=2; return true; }
	std::size_t get(std::uint8_t* data,std::size_t size,std::uint32_t){ if(!pendingResponse || size<16){ return 0; } const auto p=pending(2); for(std::size_t i=0;i<p.size();++i){ data[i]=p[i]; } pendingResponse=false; return p.size(); }
	std::uint32_t pendingReceipt(std::uint32_t) const{ if(pendingResponse){ return 0; } return receipt; }
	template<class Guard> void tickChecked(std::uint32_t,std::uint32_t,bool,bool,Guard g){ if(g()){ ++writes; } }
};
void testDispatch(){
	UsbSaveEvents events; Feature feature; SaveHidCompletion<Feature,UsbSaveEvents> hid(feature,events,7); Packet p{};
	auto response=[&](){ CHECK(hid.set(p.data(),p.size(),0,0,true,true)); auto s=events.observe(true,false); events.setup(s,{0xa1,1,0x0300,3,16}); CHECK(hid.get(3,p.data(),p.size(),0)==16); events.transfer(s,0x80,true,16); events.transfer(s,0,true,0); };
	auto run=[&](){ return hid.executeChecked(0,0,true,true,true,[](std::uint32_t token){ return token==2; }); };
	response(); CHECK(run() && feature.writes==1 && !events.permitted(7,2) && !run());
	response(); CHECK(hid.take(0,0,true,true,true) && events.permitted(7,2)); hid.reset(); CHECK(!events.permitted(7,2));
	response(); CHECK(!hid.take(0,0,true,false,true) && !run());
}
int main(){ testGate(); testDispatch(); std::cout<<"save transfer gate tests PASS\n"; }
