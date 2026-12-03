#include <reserved_keymap_store.hpp>
#include <staged_deferred_save.hpp>
#include <save_feature.hpp>
#include <save_hid_completion.hpp>
#include <usb_save_events.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
struct Port {
	std::array<std::uint8_t,8192> bytes{};
	Rp2040LayoutEvidence layout{0x200000,0x10000000,0x100fe000,0x100fe000,0x10100000,0x10100000,0x10200000,0x10100000,0x10101000};
	bool core0=true, locked=false, clean=true, parked=true, fault=false, release=true, corrupt=false;
	unsigned enters=0, leaves=0, reads=0, erases=0, programs=0;
	Port(){ bytes.fill(0xff); }
	bool onCore0() const{ return core0; }
	FlashEnter enter(){ ++enters; CHECK(!locked); if(fault){ return FlashEnter::Fault; } if(!clean || !parked){ return FlashEnter::Busy; } locked=true; return FlashEnter::Acquired; }
	bool leave(){ CHECK(locked); ++leaves; locked=false; return release; }
	Rp2040LayoutEvidence evidence(){ CHECK(locked); return layout; }
	void check(std::size_t off,std::size_t n){ CHECK(core0 && locked && clean && parked && off>=0xfe000 && off<=0x100000 && n<=0x100000-off); }
	bool read(std::size_t off,std::uint8_t* out,std::size_t n){ check(off,n); ++reads; std::copy_n(bytes.begin()+off-0xfe000,n,out); return true; }
	bool erase(std::size_t off,std::size_t n){ check(off,n); CHECK(off%4096==0 && n==4096); ++erases; std::fill_n(bytes.begin()+off-0xfe000,n,0xff); if(corrupt){ bytes[off-0xfe000]=0; } return true; }
	bool program(std::size_t off,const std::uint8_t* in,std::size_t n){ check(off,n); CHECK(off%256==0 && n==256); ++programs; for(std::size_t i=0;i<n;++i){ auto& b=bytes[off-0xfe000+i]; CHECK(b==0xff); b=in[i]; } if(corrupt){ bytes[off-0xfe000]^=1; } return true; }
};
using Flash=ReservedFlash<Port>;
void testDeferred(){
	Port p; ReservedKeymapStore<220,Port> store(p,7); Action a[220]{},b[220]{}; DynamicKeymap map(a,44,5),restored(b,44,5);
	Flash f(p,1280); KeymapStore<220,256,Flash> reader(f,7);
	StagedDeferredSave<220,decltype(store)> save(map,store,7,100);
	auto allow=[&](){ CHECK(p.locked); return true; };
	auto start=[&](){ CHECK(save.request(1,0,true,true,false)==SaveState::Pending); };
	auto step=[&](){ return save.stepChecked(1,1,true,true,false,allow); };
	auto old=[&](){ CHECK(f.run([&](Flash&){ return reader.restore(restored); })==FlashRun::Ok && b[219].usage==4); };
	CHECK(map.set(4,43,key(4)) && store.save(map,true,true)==StoreResult::Ok);
	CHECK(map.set(4,43,key(9))); start(); const auto enters=p.enters;
	CHECK(save.step(1,1,true,true,false,false)==SaveState::Pending && p.enters==enters);
	CHECK(save.step(1,1,true,true,false,true)==SaveState::Denied && p.enters==enters);
	start(); CHECK(step()==SaveState::Pending && p.erases==1); CHECK(step()==SaveState::Pending && p.erases==2);
	CHECK(save.step(2,2,true,true,false,false)==SaveState::Denied && !store.stagedPending()); old();
	// 下位予約の外部中断後に同じ上位要求から再開しない。
	start(); CHECK(step()==SaveState::Pending); CHECK(step()==SaveState::Pending); store.abortStagedSave();
	const auto stoppedEnters=p.enters; CHECK(step()==SaveState::Denied && p.enters==stoppedEnters); old();
	// 他の予約を奪わず、中断も行わない。
	CHECK(store.beginStagedSave(map,true,true,allow)==StagedStoreResult::Pending); start();
	CHECK(step()==SaveState::Busy && store.stagedPending()); save.reset(); CHECK(store.stagedPending()); store.abortStagedSave(); old();
	start(); CHECK(step()==SaveState::Pending); CHECK(step()==SaveState::Pending); save.reset(); CHECK(save.state()==SaveState::Idle && !store.stagedPending()); old();
	start(); CHECK(step()==SaveState::Pending); CHECK(step()==SaveState::Pending); CHECK(save.step(1,100,true,true,false,false)==SaveState::Expired && !store.stagedPending()); old();
	start(); CHECK(step()==SaveState::Pending); CHECK(step()==SaveState::Pending); CHECK(save.step(1,2,true,false,false,false)==SaveState::Busy && !store.stagedPending()); old();
	start(); CHECK(step()==SaveState::Pending); CHECK(step()==SaveState::Pending); CHECK(map.set(4,43,key(10))); CHECK(step()==SaveState::Conflict && !store.stagedPending()); old();
	start(); CHECK(step()==SaveState::Pending); CHECK(step()==SaveState::Pending); CHECK(save.stepChecked(1,2,true,true,false,[](){ return false; })==SaveState::Denied); old();
	start(); for(unsigned i=0;i<6;++i){ CHECK(step()==SaveState::Pending); } CHECK(step()==SaveState::Saved);
	CHECK(f.run([&](Flash&){ return reader.restore(restored); })==FlashRun::Ok && b[219].usage==10);
	start(); CHECK(step()==SaveState::Unchanged);
	CHECK(map.set(4,43,key(11))); start(); for(unsigned i=0;i<6;++i){ CHECK(step()==SaveState::Pending); } p.release=false;
	CHECK(step()==SaveState::CommitUncertain && !store.stagedPending()); CHECK(step()==SaveState::CommitUncertain);
}
void testHid(){
	constexpr std::uint32_t board=7; Port port; ReservedKeymapStore<220,Port> store(port,board); Action a[220]{},b[220]{}; DynamicKeymap map(a,44,5),restored(b,44,5);
	StagedDeferredSave<220,decltype(store)> save(map,store,board,100); Configuration config(map,board); KeymapTransaction<220> tx(map,board,100); SaveFeature<220,decltype(store),decltype(save)> feature(config,tx,save,board);
	UsbSaveEvents events; SaveHidCompletion<decltype(feature),UsbSaveEvents> dispatch(feature,events,board);
	Flash readerFlash(port,1280); KeymapStore<220,256,Flash> reader(readerFlash,board);
	std::uint32_t session=1,now=0; ConfigPacket p{},r{};
	auto exchange=[&](unsigned op,std::uint32_t token,bool finish=true){
		p={}; p[0]=1; p[1]=static_cast<std::uint8_t>(op); imageWrite32(p.data()+4,board); imageWrite32(p.data()+8,token); events.observe(true,false); CHECK(dispatch.set(p.data(),p.size(),session,now,true,true));
		const auto stamp=events.observe(true,false); events.setup(stamp,{0xa1,1,0x0300,3,16}); CHECK(dispatch.get(3,r.data(),r.size(),session)==16 && r[3]==0);
		if(finish){ events.transfer(stamp,0x80,true,16); events.transfer(stamp,0,true,0); }
		return r[12];
	};
	auto guard=[&](std::uint32_t token){ CHECK(port.locked && events.permitted(board,token)); return true; };
	auto execute=[&](){ return dispatch.executeChecked(session,now,true,true,true,guard); };
	CHECK(map.set(4,43,key(4)) && store.save(map,true,true)==StoreResult::Ok); CHECK(map.set(4,43,key(9)));
	CHECK(exchange(9,1,false)==1 && !execute()); CHECK(exchange(10,1)==1); events.traffic(false); CHECK(!execute());
	CHECK(exchange(10,1)==1 && execute() && port.erases==1 && !events.permitted(board,1) && !execute());
	CHECK(exchange(10,1)==1 && execute() && port.erases==2 && !execute());
	CHECK(exchange(10,1)==1); CHECK(dispatch.executeChecked(session,now,true,true,true,[&](std::uint32_t){ events.traffic(false); return true; }));
	CHECK(exchange(10,1)==4 && !execute()); CHECK(readerFlash.run([&](Flash&){ return reader.restore(restored); })==FlashRun::Ok && b[219].usage==4);
	CHECK(exchange(9,2)==1 && execute()); for(unsigned i=0;i<5;++i){ CHECK(exchange(10,2)==1 && execute() && !execute()); }
	CHECK(exchange(10,2)==1 && execute()); CHECK(exchange(10,2)==2 && !execute());
	CHECK(readerFlash.run([&](Flash&){ return reader.restore(restored); })==FlashRun::Ok && b[219].usage==9);
	CHECK(map.set(4,43,key(10))); CHECK(exchange(9,3)==1 && execute()); for(unsigned i=0;i<5;++i){ CHECK(exchange(10,3)==1 && execute()); }
	port.release=false; CHECK(exchange(10,3)==1 && execute()); CHECK(exchange(10,3)==10 && !execute());
}
int main(){ testDeferred(); testHid(); std::cout<<"staged deferred save tests PASS\n"; }
