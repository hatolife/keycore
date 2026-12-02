#include <keymap_store.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using Journal=StorageJournal<896,256>;
struct Flash {
	std::array<std::array<std::uint8_t,Journal::slotBytes()>,2> slots;
	unsigned erases=0;
	bool readable=true;
	Flash(){ for(auto& s:slots){ s.fill(0xff); } }
	bool read(unsigned s,std::size_t off,std::uint8_t* p,std::size_t n){ if(!readable){ return false; } CHECK(s<2 && off<=slots[s].size() && n<=slots[s].size()-off); std::copy_n(slots[s].begin()+off,n,p); return true; }
	bool erase(unsigned s){ ++erases; slots[s].fill(0xff); return true; }
	bool program(unsigned s,std::size_t off,const std::uint8_t* p,std::size_t n){ CHECK(off%256==0 && n==256); for(std::size_t i=0;i<n;++i){ CHECK((slots[s][off+i]&p[i])==p[i]); slots[s][off+i]&=p[i]; } return true; }
};
void testStore(){
	Flash f; KeymapStore<220,256,Flash> store(f,0x53533434); Action a[220]{},b[220]{}; DynamicKeymap src(a,44,5),dest(b,44,5);
	static_assert(Journal::slotBytes()==1280,"SS44 geometry");
	CHECK(src.set(4,43,key(4,2))); CHECK(!store.restore(dest)); CHECK(store.save(src,false,true)==StoreResult::Denied); CHECK(store.save(src,true,false)==StoreResult::Busy); CHECK(f.erases==0);
	CHECK(store.save(src,true,true)==StoreResult::Ok); CHECK(f.erases==1); CHECK(store.save(src,true,true)==StoreResult::Unchanged); CHECK(f.erases==1);
	CHECK(store.restore(dest) && b[219].usage==4 && b[219].mods==2);
	CHECK(src.set(4,43,key(7))); CHECK(store.save(src,true,true)==StoreResult::Ok); CHECK(f.erases==2); CHECK(store.restore(dest) && b[219].usage==7);
	KeymapStore<220,256,Flash> other(f,7); CHECK(!other.restore(dest) && b[219].usage==7);
	f.slots[1][20]^=1; CHECK(store.restore(dest) && b[219].usage==4);
	f.readable=false; CHECK(store.save(src,true,true)==StoreResult::StorageError && f.erases==2); CHECK(!store.restore(dest) && b[219].usage==4);
}
int main(){ testStore(); std::cout<<"keymap store tests PASS\n"; }
