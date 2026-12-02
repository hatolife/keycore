#include <startup_restore.hpp>
#include <reserved_flash.hpp>
#include <keymap_store.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
struct Port {
	std::array<std::uint8_t,8192> bytes{};
	Rp2040LayoutEvidence e{0x200000,0x10000000,0x100fe000,0x100fe000,0x10100000,0x10100000,0x10200000,0x10100000,0x10101000};
	bool locked=false, failRead=false; unsigned reads=0, writes=0;
	Port(){ bytes.fill(0xff); }
	bool onCore0(){ return true; }
	FlashEnter enter(){ locked=true; return FlashEnter::Acquired; }
	bool leave(){ locked=false; return true; }
	Rp2040LayoutEvidence evidence(){ return e; }
	void check(std::size_t off,std::size_t n){ CHECK(off>=0xfe000 && off<=0x100000 && n<=0x100000-off); }
	bool read(std::size_t off,std::uint8_t* out,std::size_t n){ check(off,n); ++reads; if(failRead){ return false; } std::copy_n(bytes.begin()+off-0xfe000,n,out); return true; }
	bool erase(std::size_t off,std::size_t n){ CHECK(locked); check(off,n); ++writes; std::fill_n(bytes.begin()+off-0xfe000,n,0xff); return true; }
	bool program(std::size_t off,const std::uint8_t* in,std::size_t n){ CHECK(locked); check(off,n); ++writes; std::copy_n(in,n,bytes.begin()+off-0xfe000); return true; }
};
struct Reader {
	Port& p;
	Rp2040LayoutEvidence evidence(){ return p.evidence(); }
	bool read(std::size_t off,std::uint8_t* out,std::size_t n){ CHECK(!p.locked); return p.read(off,out,n); }
};
void testRestore(){
	Port p; Reader reader{p}; ReservedFlash<Port> f(p,512); KeymapStore<2,256,decltype(f)> store(f,7); Action a[2]{key(4),key(5)}, b[2]{key(8),key(9)}; DynamicKeymap map(a,2,1), target(b,2,1); StartupRestore<2> restore;
	CHECK(!restore.restore(target,7,reader) && b[0].usage==8 && !p.writes);
	CHECK(f.run([&](auto&){ return store.save(map,true,true)==StoreResult::Ok; })==FlashRun::Ok); const auto writes=p.writes;
	CHECK(!restore.restore(target,8,reader) && b[0].usage==8 && p.writes==writes);
	p.e.capacity=0; const auto reads=p.reads; CHECK(!restore.restore(target,7,reader) && p.reads==reads); p.e.capacity=0x200000;
	p.failRead=true; CHECK(!restore.restore(target,7,reader) && b[0].usage==8); p.failRead=false;
	CHECK(restore.restore(target,7,reader) && b[0].usage==4 && b[1].usage==5 && p.writes==writes);
	CHECK(target.set(0,0,key(8))); p.bytes[8]^=1; CHECK(!restore.restore(target,7,reader) && b[0].usage==8 && p.writes==writes);
}
int main(){ testRestore(); std::cout<<"startup restore tests PASS\n"; }
