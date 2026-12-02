#include <reserved_flash.hpp>
#include <keymap_store.hpp>
#include <cstdlib>
#include <iostream>
#include <limits>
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
void testGuards(){
	Port p; Flash f(p,512); std::array<std::uint8_t,256> data{}; unsigned calls=0;
	auto op=[&](Flash& b){ ++calls; return b.erase(0); };
	CHECK(!f.erase(0) && !f.program(0,0,data.data(),data.size()) && !f.read(0,0,data.data(),1)); CHECK(!p.enters && !p.erases);
	p.core0=false; CHECK(f.run(op)==FlashRun::Invalid && !p.enters); p.core0=true;
	p.clean=false; CHECK(f.run(op)==FlashRun::Busy && !calls); p.clean=true;
	p.parked=false; CHECK(f.run(op)==FlashRun::Busy && !calls); p.parked=true;
	p.layout.capacity=0; CHECK(f.run(op)==FlashRun::Invalid && !calls && p.leaves==1); p.layout.capacity=0x200000;
	CHECK(f.run([&](Flash& b){ CHECK(!b.erase(2)); CHECK(!b.erase(0)); return true; })==FlashRun::Failed && !p.erases);
	CHECK(f.run([&](Flash& b){ CHECK(!b.program(0,1,data.data(),256)); return true; })==FlashRun::Failed && !p.programs);
	CHECK(f.run([&](Flash& b){ CHECK(!b.read(0,std::numeric_limits<std::size_t>::max(),data.data(),1)); return true; })==FlashRun::Failed);
	CHECK(f.run([&](Flash& b){ CHECK(b.erase(0)); CHECK(b.program(0,0,data.data(),256)); CHECK(!b.program(0,0,data.data(),256)); return true; })==FlashRun::Failed && p.programs==1);
	p.corrupt=true; CHECK(f.run(op)==FlashRun::Failed); p.corrupt=false; CHECK(f.run(op)==FlashRun::Ok);
	p.corrupt=true; CHECK(f.run([&](Flash& b){ return b.program(0,0,data.data(),256); })==FlashRun::Failed); p.corrupt=false;
	CHECK(f.run([&](Flash& b){ CHECK(b.run(op)==FlashRun::Busy); return b.erase(0); })==FlashRun::Failed);
	p.release=false; CHECK(f.run(op)==FlashRun::Fault && f.faulted()); const auto erases=p.erases; CHECK(f.run(op)==FlashRun::Fault && p.erases==erases);
	Port p2; Flash f2(p2,512); p2.fault=true; CHECK(f2.run(op)==FlashRun::Fault && f2.faulted() && !p2.leaves);
}
void testJournal(){
	Port p; Flash f(p,512); Action a[2]{key(4),key(5)}, b[2]{}; DynamicKeymap map(a,2,1), restored(b,2,1); KeymapStore<2,256,Flash> store(f,7);
	CHECK(store.slotBytes()==512); CHECK(f.run([&](Flash&){ return store.save(map,true,true)==StoreResult::Ok; })==FlashRun::Ok);
	CHECK(f.run([&](Flash&){ return store.restore(restored); })==FlashRun::Ok && b[0].usage==4);
	const auto erases=p.erases; CHECK(f.run([&](Flash&){ return store.save(map,true,true)==StoreResult::Unchanged; })==FlashRun::Ok && p.erases==erases);
	CHECK(map.set(0,0,key(9))); p.corrupt=true; CHECK(f.run([&](Flash&){ return store.save(map,true,true)==StoreResult::Ok; })==FlashRun::Failed); p.corrupt=false;
	CHECK(f.run([&](Flash&){ return store.restore(restored); })==FlashRun::Ok && b[0].usage==4);
	CHECK(f.run([&](Flash&){ return store.save(map,true,true)==StoreResult::Ok; })==FlashRun::Ok);
	CHECK(f.run([&](Flash&){ return store.restore(restored); })==FlashRun::Ok && b[0].usage==9);
}
int main(){ testGuards(); testJournal(); std::cout<<"reserved flash tests PASS\n"; }
