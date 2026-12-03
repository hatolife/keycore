#include <flash/staged_reserved_port.hpp>
#include <reserved_keymap_store.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
namespace {
std::array<std::uint8_t,8192> bytes;
bool locked=false, irq=false, permit=true, armOk=true;
bool (*armed)(void)=nullptr;
unsigned arms=0, checks=0, erases=0, programs=0;
bool finalCheck(){ CHECK(locked && irq); ++checks; return permit; }
bool authorized(){ CHECK(locked && armed && !irq); irq=true; const bool ok=armed(); irq=false; return ok; }
void range(std::size_t off,std::size_t n){ CHECK(locked && off>=0xfe000 && off<=0x100000 && n<=0x100000-off); }
}
extern "C" kc_flash_enter_t keycore_flash_enter(){ CHECK(!locked); locked=true; armed=nullptr; return KC_FLASH_ACQUIRED; }
extern "C" bool keycore_flash_leave(){ CHECK(locked && !irq); locked=false; armed=nullptr; return true; }
extern "C" bool keycore_flash_arm_write(bool (*check)(void)){ CHECK(locked && !irq); if(!armOk || !check || armed){ return false; } armed=check; ++arms; return true; }
extern "C" kc_flash_evidence_t keycore_flash_evidence(){ CHECK(locked); return {0x200000,0x10000000,0x100fe000,0x100fe000,0x10100000,0x10100000,0x10200000,0x10100000,0x10101000}; }
extern "C" bool keycore_flash_read(std::size_t off,std::uint8_t* out,std::size_t n){ range(off,n); std::copy_n(bytes.begin()+off-0xfe000,n,out); return true; }
extern "C" bool keycore_flash_erase(std::size_t off,std::size_t n){ range(off,n); CHECK(off%4096==0 && n==4096); if(!authorized()){ return false; } ++erases; std::fill_n(bytes.begin()+off-0xfe000,n,0xff); return true; }
extern "C" bool keycore_flash_program(std::size_t off,const std::uint8_t* in,std::size_t n){ range(off,n); CHECK(off%256==0 && n==256); if(!authorized()){ return false; } ++programs; for(std::size_t i=0;i<n;++i){ auto& b=bytes[off-0xfe000+i]; CHECK(b==0xff); b=in[i]; } return true; }
void testStagedPort(){
	using R=StagedStoreResult;
	bytes.fill(0xff); StagedRp2040FlashPort port(finalCheck); ReservedKeymapStore<220,StagedRp2040FlashPort> store(port,7);
	Action a[220]{},b[220]{}; DynamicKeymap map(a,44,5),restored(b,44,5);
	ReservedFlash<Rp2040FlashPort> readFlash(port,1280); KeymapStore<220,256,decltype(readFlash)> reader(readFlash,7);
	auto guard=[](){ CHECK(locked && !irq); return true; };
	auto restore=[&](unsigned usage){ CHECK(readFlash.run([&](decltype(readFlash)&){ return reader.restore(restored); })==FlashRun::Ok && b[219].usage==usage); };
	CHECK(map.set(4,43,key(4))); CHECK(store.beginStagedSave(map,true,true,guard)==R::Pending && !arms && !checks);
	for(unsigned i=0;i<5;++i){ CHECK(store.advanceStagedSave(map,guard)==R::Pending && arms==i+1 && checks==arms && erases+programs==arms && !locked); }
	CHECK(store.advanceStagedSave(map,guard)==R::Saved && arms==6 && checks==arms && erases+programs==arms); restore(4);
	CHECK(map.set(4,43,key(9))); CHECK(store.beginStagedSave(map,true,true,guard)==R::Pending && arms==6); permit=false;
	CHECK(store.advanceStagedSave(map,guard)==R::StorageError && arms==7 && checks==7 && erases+programs==6 && !store.stagedPending()); restore(4); permit=true;
	CHECK(store.beginStagedSave(map,true,true,guard)==R::Pending); armOk=false;
	CHECK(store.advanceStagedSave(map,guard)==R::StorageError && arms==7 && checks==7 && erases+programs==6); armOk=true; restore(4);
	CHECK(store.beginStagedSave(map,true,true,guard)==R::Pending); for(unsigned i=0;i<5;++i){ CHECK(store.advanceStagedSave(map,guard)==R::Pending); } permit=false;
	CHECK(store.advanceStagedSave(map,guard)==R::CommitUncertain && !store.stagedPending()); restore(4); permit=true;
	StagedRp2040FlashPort denied(nullptr); CHECK(denied.enter()==FlashEnter::Acquired); CHECK(!denied.erase(0xfe000,4096)); CHECK(denied.leave());
	CHECK(port.enter()==FlashEnter::Acquired); CHECK(port.erase(0xff000,4096)); const auto writes=erases+programs; CHECK(!port.erase(0xff000,4096) && writes==erases+programs); CHECK(port.leave());
}
int main(){ testStagedPort(); std::cout<<"staged RP2040 Flash port tests PASS\n"; }
