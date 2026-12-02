#include <save_feature.hpp>
#include <save_hid_completion.hpp>
#include <usb_save_events.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
struct Store {
	unsigned writes=0;
	StoreResult save(const DynamicKeymap&,bool allowed,bool idle){ CHECK(allowed && idle); ++writes; return StoreResult::Ok; }
};
void testDispatch(){
	constexpr std::uint32_t board=7; Action a[2]{key(4),key(5)}; DynamicKeymap map(a,2,1); Store store;
	DeferredSave<2,Store> save(map,store,board,100); Configuration config(map,board); KeymapTransaction<2> tx(map,board,100); SaveFeature<2,Store> feature(config,tx,save,board);
	UsbSaveEvents events; SaveHidCompletion<decltype(feature),UsbSaveEvents> dispatch(feature,events,board);
	const UsbControlRequest request{0xa1,1,0x0300,3,16}; std::uint32_t session=1,now=0; ConfigPacket p{},r{};
	auto set=[&](unsigned op,std::uint32_t token){ p={}; p[0]=1; p[1]=static_cast<std::uint8_t>(op); imageWrite32(p.data()+4,board); imageWrite32(p.data()+8,token); events.observe(true,false); CHECK(dispatch.set(p.data(),p.size(),session,now,true,true)); CHECK(!feature.pendingReceipt(session)); };
	auto get=[&](std::uint8_t interfaceNumber=3){ const auto stamp=events.observe(true,false); events.setup(stamp,request); CHECK(dispatch.get(interfaceNumber,r.data(),r.size(),session)==16 && r[3]==0 && r[12]==1); return stamp; };
	auto finish=[&](UsbControlEpoch stamp){ events.transfer(stamp,0x80,true,16); events.transfer(stamp,0,true,0); };
	auto take=[&](bool allowed=true,bool idle=true,bool ready=true){ return dispatch.take(session,now,allowed,idle,ready); };
	auto execute=[&](){ feature.tick(session,now,true,true,true); };
	set(9,1); CHECK(!take()); auto stamp=get(); CHECK(feature.pendingReceipt(session)==1 && !take());
	events.transfer(stamp,0x80,true,16); CHECK(!take()); events.transfer(stamp,0,true,0); CHECK(!take(true,true,false)); CHECK(take()); execute(); CHECK(store.writes==1 && !take());
	set(9,2); stamp=get(); finish(stamp); ++session; CHECK(!take() && store.writes==1);
	set(9,1); stamp=get(); finish(stamp); CHECK(!take(false) && !take()); CHECK(store.writes==1);
	set(9,2); stamp=get(); finish(stamp); CHECK(!take(true,false) && !take()); CHECK(store.writes==1);
	set(9,3); stamp=get(); finish(stamp); events.observe(true,false); CHECK(!take());
	set(10,3); stamp=get(); finish(stamp); CHECK(take()); execute(); CHECK(store.writes==2);
	set(9,4); stamp=get(4); finish(stamp); CHECK(!take());
	set(10,4); stamp=get(); finish(stamp); CHECK(map.set(0,0,key(9))); CHECK(!take() && store.writes==2);
	set(9,5); stamp=get(); finish(stamp); now+=100; CHECK(!take() && store.writes==2);
	set(9,6); stamp=get(); finish(stamp); dispatch.reset(); CHECK(!take());
	set(9,6); CHECK(!take()); stamp=get(); finish(stamp); CHECK(take()); execute(); CHECK(store.writes==3);
}
int main(){ testDispatch(); std::cout<<"save HID completion tests PASS\n"; }
