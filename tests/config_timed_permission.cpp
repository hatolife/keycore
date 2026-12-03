#include <config_timed_permission.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using S=ConfigSaveApproval;
void testApproval(){
	ConfigTimedPermission permit; ConfigPermissionContext c{1,1,true}; std::uint32_t t=0xfffffff0u;
	CHECK(!permit.requestSave(c,t,1) && !permit.claimSave(c,t,1));
	CHECK(permit.physicalGesture(c,t) && permit.poll(c,t) && permit.saveState()==S::None);
	CHECK(!permit.physicalGesture(c,t+5)); CHECK(permit.requestSave(c,t+10,1) && permit.saveState()==S::Waiting);
	CHECK(!permit.claimSave(c,t+11,1) && !permit.allowsSave(c,t+11,1));
	CHECK(permit.physicalGesture(c,t+20) && permit.saveState()==S::Approved);
	CHECK(!permit.physicalGesture(c,t+21)); CHECK(permit.claimSave(c,t+21,1)); CHECK(!permit.claimSave(c,t+22,1));
	CHECK(permit.allowsSave(c,t+100,1) && permit.allowsSave(c,t+29999,1));
	CHECK(!permit.allowsSave(c,t+30010,1) && permit.saveState()==S::None);
	CHECK(!permit.requestSave(c,t+30011,1) && permit.requestSave(c,t+30011,2));
	CHECK(permit.physicalGesture(c,t+30012)); CHECK(!permit.claimSave(c,t+30013,3) && permit.saveState()==S::None);
	CHECK(permit.requestSave(c,t+30014,3) && permit.physicalGesture(c,t+30015) && permit.claimSave(c,t+30016,3));
	CHECK(!permit.allowsSave(c,t+30017,4) && !permit.allowsSave(c,t+30018,3));
	CHECK(permit.requestSave(c,t+30019,4)); permit.finishSave(); CHECK(!permit.requestSave(c,t+30020,4));
	CHECK(!permit.physicalGesture(c,t+299999)); CHECK(!permit.poll(c,t+300000)); CHECK(permit.physicalGesture(c,t+300001));
	CHECK(!permit.requestSave(c,t+300002,1));
}
void testInvalidation(){
	for(unsigned i=0;i<5;++i){
		ConfigTimedPermission p; ConfigPermissionContext c{1,1,true}; std::uint32_t now=100;
		CHECK(p.physicalGesture(c,now) && p.requestSave(c,now,1) && p.physicalGesture(c,now) && p.claimSave(c,now,1));
		if(i==0){ ++c.usb; }
		if(i==1){ ++c.mode; }
		if(i==2){ c.eligible=false; }
		if(i==3){ --now; }
		if(i==4){ p.reset(); }
		CHECK(!p.allowsSave(c,now,1) && p.saveState()==S::None);
		c={1,1,true}; CHECK(!p.allowsSave(c,100,1)); CHECK(p.physicalGesture(c,100)); CHECK(!p.requestSave(c,100,1));
	}
	ConfigTimedPermission invalid(300001,30000),shorter(1000,2000); CHECK(!invalid.valid() && !shorter.valid()); CHECK(!invalid.physicalGesture({1,1,true},0));
	ConfigTimedPermission p; CHECK(!p.physicalGesture({0,1,true},0) && !p.physicalGesture({1,0,true},0) && !p.physicalGesture({1,1,false},0));
	ConfigPermissionContext c{1,1,true}; CHECK(p.physicalGesture(c,100)); ++c.usb; CHECK(!p.physicalGesture(c,101)); CHECK(p.physicalGesture(c,102));
}
int main(){ testApproval(); testInvalidation(); std::cout<<"configuration timed permission tests PASS\n"; }
