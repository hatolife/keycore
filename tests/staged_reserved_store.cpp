#include <reserved_keymap_store.hpp>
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
void testStagedReservedStore(){
	using R=StagedStoreResult;
	Port p; ReservedKeymapStore<220,Port> store(p,7); Action a[220]{},b[220]{}; DynamicKeymap map(a,44,5),restored(b,44,5);
	Flash f(p,1280); KeymapStore<220,256,Flash> reader(f,7);
	auto allow=[&](){ CHECK(p.locked); return true; };
	CHECK(map.set(4,43,key(4)) && store.save(map,true,true)==StoreResult::Ok);
	CHECK(map.set(4,43,key(9)));
	CHECK(store.beginStagedSave(map,true,true,[&](){ CHECK(p.locked); return false; })==R::Denied);
	CHECK(store.beginStagedSave(map,true,true,allow)==R::Pending && !p.locked);
	CHECK(store.save(map,true,true)==StoreResult::Busy && store.beginStagedSave(map,true,true,allow)==R::Busy);
	unsigned enters=p.enters, leaves=p.leaves, erases=p.erases, programs=p.programs;
	CHECK(store.advanceStagedSave(map,allow)==R::Pending && p.enters==enters+1 && p.leaves==leaves+1 && p.erases==erases+1 && p.programs==programs && !p.locked);
	p.clean=false; CHECK(store.advanceStagedSave(map,allow)==R::Busy && !store.stagedPending()); p.clean=true;
	CHECK(store.advanceStagedSave(map,allow)==R::Busy && p.programs==programs);
	CHECK(f.run([&](Flash&){ return reader.restore(restored); })==FlashRun::Ok && b[219].usage==4);
	CHECK(store.beginStagedSave(map,true,true,allow)==R::Pending); CHECK(store.advanceStagedSave(map,allow)==R::Pending);
	p.layout.capacity=0; CHECK(store.advanceStagedSave(map,allow)==R::Invalid && !store.stagedPending()); p.layout.capacity=0x200000;
	CHECK(store.beginStagedSave(map,true,true,allow)==R::Pending); CHECK(store.advanceStagedSave(map,allow)==R::Pending);
	for(unsigned i=0;i<4;++i){ enters=p.enters; leaves=p.leaves; programs=p.programs; CHECK(store.advanceStagedSave(map,allow)==R::Pending && p.enters==enters+1 && p.leaves==leaves+1 && p.programs==programs+1 && !p.locked); }
	unsigned calls=0; CHECK(store.advanceStagedSave(map,[&](){ CHECK(p.locked); return ++calls==1; })==R::Aborted && calls==2);
	CHECK(f.run([&](Flash&){ return reader.restore(restored); })==FlashRun::Ok && b[219].usage==4);
	CHECK(store.beginStagedSave(map,true,true,allow)==R::Pending); for(unsigned i=0;i<5;++i){ CHECK(store.advanceStagedSave(map,allow)==R::Pending); }
	CHECK(store.advanceStagedSave(map,allow)==R::Saved && !p.locked);
	CHECK(f.run([&](Flash&){ return reader.restore(restored); })==FlashRun::Ok && b[219].usage==9);
	CHECK(store.beginStagedSave(map,true,true,allow)==R::Unchanged);
	CHECK(map.set(4,43,key(10)) && store.beginStagedSave(map,true,true,allow)==R::Pending); store.abortStagedSave(); CHECK(store.stagedState()==R::Aborted);
	CHECK(store.beginStagedSave(map,true,true,allow)==R::Pending); for(unsigned i=0;i<5;++i){ CHECK(store.advanceStagedSave(map,allow)==R::Pending); }
	p.release=false; CHECK(store.advanceStagedSave(map,allow)==R::CommitUncertain && store.faulted()); p.release=true;
	CHECK(f.run([&](Flash&){ return reader.restore(restored); })==FlashRun::Ok && b[219].usage==10);
	enters=p.enters; CHECK(store.beginStagedSave(map,true,true,allow)==R::StorageError && p.enters==enters);
}
int main(){ testStagedReservedStore(); std::cout<<"staged reserved store tests PASS\n"; }
