#include <config_physical_controller.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using S=ConfigSaveApproval;
void testController(){
	ConfigPhysicalController c({ConfigGestureKind::ChordHold,3,100,150},15); ConfigPermissionContext ctx{1,1,true}; std::uint32_t t=0;
	auto sample=[&](std::uint32_t keys){ const bool result=c.sample(ctx,keys,keys,t); t+=5; return result; };
	auto release=[&](){ for(unsigned i=0;i<5;++i){ CHECK(!sample(0)); } };
	auto press=[&](){ for(unsigned i=0;i<20;++i){ CHECK(!sample(3)); } CHECK(sample(3)); };
	release(); press(); CHECK(c.poll(ctx,t) && c.saveState()==S::None);
	release(); for(unsigned i=0;i<10;++i){ CHECK(!sample(3)); }
	CHECK(c.requestSave(ctx,t,1));
	for(unsigned i=0;i<50;++i){ CHECK(!sample(3)); }
	CHECK(c.saveState()==S::Waiting && !c.claimSave(ctx,t,1));
	release(); press(); CHECK(c.claimSave(ctx,t,1)); release();
	// Flash中の走査停止では新規物理操作を発行しないが、同じ承認済み予約は期限まで保持する。
	t+=100; CHECK(!sample(3)); CHECK(c.allowsSave(ctx,t,1));
	++ctx.mode; CHECK(!c.allowsSave(ctx,t,1)); for(unsigned i=0;i<50;++i){ CHECK(!sample(3)); }
	release(); press(); CHECK(!c.requestSave(ctx,t,1) && c.requestSave(ctx,t,2));
	release(); press(); CHECK(c.claimSave(ctx,t,2)); ctx.eligible=false; CHECK(!c.allowsSave(ctx,t,2));
	ctx.eligible=true; for(unsigned i=0;i<50;++i){ CHECK(!sample(3)); } release(); press(); CHECK(c.requestSave(ctx,t,3));
	release(); press(); CHECK(c.claimSave(ctx,t,3)); c.finishSave(); CHECK(!c.allowsSave(ctx,t,3));
}
int main(){ testController(); std::cout<<"configuration physical controller tests PASS\n"; }
