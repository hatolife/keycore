#include "rosc_clock_health.hpp"
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
// 許容するREF/SYS経路以外を、選択ビットの複数立ち・切替中も含めて列挙する。
void testClock(){
	unsigned count=0;
	for(unsigned status=0;status<8;++status){
		for(unsigned ref=0;ref<4;++ref){
			for(unsigned rs=0;rs<16;++rs){
				for(unsigned sys=0;sys<2;++sys){
					for(unsigned aux=0;aux<8;++aux){
						for(unsigned ss=0;ss<8;++ss){
							const bool expected=status==3 && ref==2 && rs==4 && ((sys==0 && ss==1) || (sys==1 && ss==2 && (aux==0 || aux==1 || aux==3)));
							CHECK(roscClockUsable(status&1,status&2,status&4,ref,rs,sys,aux,ss)==expected);
							++count;
						}
					}
				}
			}
		}
	}
	CHECK(count==65536);
	CHECK(!roscClockUsable(true,true,false,2,0x80000004,1,0,2));
	CHECK(!roscClockUsable(true,true,false,2,4,1,0,0x80000002));
}
int main(){ testClock(); std::cout<<"ROSC clock health tests PASS\n"; }
