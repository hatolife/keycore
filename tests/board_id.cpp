#include <configuration.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
void testBoard(){
	Action actions[2]{}; DynamicKeymap map(actions,2,1); Configuration known(map,0x53533434), legacy(map);
	ConfigPacket req{}; req[0]=1; req[1]=4; req[2]=55;
	auto res=known.process(req); CHECK(res[3]==0 && res[2]==55 && res[8]==0x34 && res[9]==0x34 && res[10]==0x53 && res[11]==0x53);
	CHECK(legacy.process(req)[3]==3);
	for(unsigned i=3;i<16;++i){ req[i]=1; CHECK(known.process(req)[3]==2); req[i]=0; }
	CHECK(actions[0].usage==0 && actions[1].usage==0);
	req[1]=1; res=known.process(req); CHECK(res[3]==0 && res[4]==2 && res[6]==1 && res[10]==0 && res[11]==0);
}
int main(){ testBoard(); std::cout<<"board ID tests PASS\n"; }
