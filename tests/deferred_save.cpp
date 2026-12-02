#include <deferred_save.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using Journal=StorageJournal<24,16>;
struct Flash {
	std::array<std::array<std::uint8_t,Journal::slotBytes()>,2> slots;
	unsigned erases=0;
	bool fail=false;
	Flash(){ for(auto& s:slots){ s.fill(0xff); } }
	bool read(unsigned s,std::size_t off,std::uint8_t* p,std::size_t n){ CHECK(s<2 && off<=slots[s].size() && n<=slots[s].size()-off); std::copy_n(slots[s].begin()+off,n,p); return true; }
	bool erase(unsigned s){ ++erases; if(fail){ return false; } slots[s].fill(0xff); return true; }
	bool program(unsigned s,std::size_t off,const std::uint8_t* p,std::size_t n){ CHECK(s<2 && off%16==0 && n==16 && off+n<=slots[s].size()); for(std::size_t i=0;i<n;++i){ CHECK((slots[s][off+i]&p[i])==p[i]); slots[s][off+i]&=p[i]; } return true; }
};
void testSave(){
	Flash f; constexpr std::uint32_t board=7; Action a[2]{key(4),key(5)}, b[2]{}; DynamicKeymap map(a,2,1), restored(b,2,1);
	KeymapStore<2,16,Flash> store(f,board); DeferredSave<2,decltype(store)> save(map,store,board,100);
	CHECK(save.request(1,0,false,true,false)==SaveState::Denied); CHECK(save.request(1,0,true,false,false)==SaveState::Busy); CHECK(save.request(1,0,true,true,true)==SaveState::Busy);
	CHECK(save.request(1,0,true,true,false)==SaveState::Pending); CHECK(save.request(1,1,true,true,false)==SaveState::Busy && save.pending()); CHECK(save.step(1,2,true,true,false,false)==SaveState::Pending && f.erases==0);
	CHECK(save.step(2,3,true,true,false,true)==SaveState::Denied && f.erases==0);
	CHECK(save.request(2,4,true,true,false)==SaveState::Pending); CHECK(save.step(2,5,false,true,false,true)==SaveState::Denied && f.erases==0);
	CHECK(save.request(2,6,true,true,false)==SaveState::Pending); CHECK(save.step(2,7,true,true,true,true)==SaveState::Busy && f.erases==0);
	CHECK(save.request(2,8,true,true,false)==SaveState::Pending); CHECK(map.set(0,1,key(9))); CHECK(save.step(2,9,true,true,false,true)==SaveState::Conflict && f.erases==0);
	CHECK(save.request(2,0xfffffff0u,true,true,false)==SaveState::Pending); CHECK(save.step(2,84,true,true,false,true)==SaveState::Expired && f.erases==0);
	CHECK(save.request(2,90,true,true,false)==SaveState::Pending); save.reset(); CHECK(save.step(2,91,true,true,false,true)==SaveState::Idle && f.erases==0);
	CHECK(save.request(2,100,true,true,false)==SaveState::Pending); CHECK(save.step(2,101,true,true,false,true)==SaveState::Saved && f.erases==1); CHECK(store.restore(restored) && b[1].usage==9);
	CHECK(save.request(2,102,true,true,false)==SaveState::Pending); CHECK(save.step(2,103,true,true,false,true)==SaveState::Unchanged && f.erases==1);
	CHECK(map.set(0,1,key(10))); CHECK(save.request(2,104,true,true,false)==SaveState::Pending); f.fail=true; CHECK(save.step(2,105,true,true,false,true)==SaveState::StorageError && f.erases==2); CHECK(save.step(2,106,true,true,false,true)==SaveState::StorageError && f.erases==2); CHECK(store.restore(restored) && b[1].usage==9);
}
int main(){ testSave(); std::cout<<"deferred save tests PASS\n"; }
