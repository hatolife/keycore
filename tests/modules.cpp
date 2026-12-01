#include <matrix.hpp>
#include <split.hpp>
#include <dynamic_keymap.hpp>
#include <vector>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
int main(){
	std::size_t map[]={0,1,2,99}; Debounce d[3]{}; Matrix m(map,d,2,2,3);
	std::vector<Event> events; auto emit=[&](Event e){ events.push_back(e); };
	std::size_t row=0; bool raw[2][2]={{true,false},{true,true}};
	auto scan=[&](unsigned t){ m.scan(t,5,[&](std::size_t r){ row=r; },[&](std::size_t c){ return raw[row][c]; },[](std::size_t){},emit); };
	scan(0); scan(5); CHECK(events.size()==2 && events[0].key==0 && events[1].key==2);
	bool remote[2]={}, snapshot[]={true,false}; RemoteKeys r(remote,2,3); CHECK(!r.snapshot(snapshot,1,10,emit)); CHECK(r.snapshot(snapshot,2,10,emit)); CHECK(events.back().key==3 && events.back().down);
	r.tick(19,10,emit); CHECK(events.back().down); r.tick(20,10,emit); CHECK(events.back().key==3 && !events.back().down && events.back().cancel);
	Action actions[4]{}; DynamicKeymap k(actions,2,2); CHECK(k.set(1,1,key(4))); CHECK(actions[3].usage==4); CHECK(!k.set(2,0,key(4))); CHECK(!k.set(0,0,key(1)));
	std::cout<<"module tests PASS\n";
}
