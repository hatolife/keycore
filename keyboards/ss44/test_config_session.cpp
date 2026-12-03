#include "config_session.hpp"
#include <cstdlib>
#include <iostream>
using namespace ss44;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
void testSession(){
	ConfigSession session; bool pending=false; unsigned resets=0;
	auto reset=[&](){ pending=false; ++resets; };
	CHECK(!session.sync(0,true,reset) && resets==0);
	CHECK(session.connect(true,reset) && resets==1);
	pending=true; CHECK(session.sync(0,true,reset) && pending && resets==1);
	CHECK(!session.connect(true,reset) && pending);
	// mountedがtrueのままバスリセットが到着する場合も応答を破棄する。
	CHECK(!session.sync(1,true,reset) && !pending && resets==2);
	CHECK(!session.sync(1,true,reset) && resets==2);
	CHECK(session.connect(true,reset) && resets==3);
	pending=true; CHECK(!session.sync(1,false,reset) && !pending && resets==4);
	CHECK(!session.connect(false,reset) && resets==4);
	CHECK(!session.sync(2,true,reset) && resets==5);
	CHECK(session.connect(true,reset) && resets==6);
	pending=true; CHECK(!session.sync(4,true,reset) && !pending && resets==7);
	CHECK(session.connect(true,reset) && resets==8);
	pending=true; CHECK(session.sync(4,true,reset) && pending);
}
int main(){ testSession(); std::cout<<"SS44 configuration session PASS\n"; }
