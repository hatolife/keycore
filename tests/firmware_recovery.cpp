#include "../keycore/platform/rp2350/firmware_recovery.hpp"
using namespace keycore::rp2350;
using Banks=std::array<BankImage,2>;
using Groups=std::array<std::array<std::uint32_t,3>,3>;
#ifdef KEYCORE_ARM_LINK_PROBE
extern "C" bool check_groups(const Groups& groups,RollbackFloor& out){ return readRollbackFloor(groups,out); }
extern "C" void check_boot(const BootRecord& r,RollbackFloor f,const Banks& b,BootPlan& p){
	p=FirmwareRecovery::boot(r,f,b);
}
extern "C" bool check_confirmation(const BootRecord& r,RollbackFloor f,const Banks& b,
		const BankImage& running,bool passed,BootRecord& result){
	return FirmwareRecovery::confirm(r,f,b,running,passed,result);
}
#else
#include <algorithm>
#include <cstdlib>
#include <iostream>
namespace {
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using Action=BootAction;
using Phase=BootPhase;
using Policy=FirmwareRecovery;
void groups(){
	for(unsigned n=0;n<=72;++n){
		Groups g{}; RollbackFloor f{};
		for(unsigned i=0;i<n;++i){
			for(auto& lane:g[i/24]){ lane|=1u<<(i%24); }
		}
		const bool valid=n && n<72;
		CHECK(readRollbackFloor(g,f)==valid && f.valid()==valid);
		if(valid){ CHECK(f.minimum==n && f.bits==72); }
		for(auto& group:g){
			for(auto& lane:group){
				for(unsigned bit=0;bit<32;++bit){
					lane^=1u<<bit; CHECK(!readRollbackFloor(g,f) && !f.valid()); lane^=1u<<bit;
				}
			}
		}
	}
	Groups g{}; RollbackFloor f{};
	g[0].fill(9); CHECK(readRollbackFloor(g,f) && f.minimum==4);
	g[1].fill(1); CHECK(!readRollbackFloor(g,f));
	g[0].fill(0xffffff); CHECK(readRollbackFloor(g,f) && f.minimum==25);
	g[1].fill(1u<<24); CHECK(!readRollbackFloor(g,f));
}
void steps(){
	for(std::uint8_t slot:{0,1}){
		const BankImage a{{{1}},0x80000,23,slot};
		const BankImage b{{{2}},0x90000,25,static_cast<std::uint8_t>(1-slot)};
		const RollbackFloor old{23,48};
		Banks both; both[a.slot]=a; both[b.slot]=b;
		const BootRecord initial{Phase::Stable,a,{}}, ready{Phase::Prepared,a,b};
		// 発行途中の停止は旧記録か新記録のいずれかを再読出しする。実記録の原子性は別条件。
		auto plan=Policy::boot(initial,old,both);
		CHECK(plan.action==Action::Current && plan.record.current==a);
		plan=Policy::boot(ready,old,both);
		CHECK(plan.action==Action::TryOnce && plan.record.next==b && plan.record.phase==Phase::Trying);
		const auto trial=plan.record;
		auto afterReset=Policy::boot(trial,old,both);
		CHECK(afterReset.action==Action::Current && afterReset.record.current==a &&
			afterReset.record.phase==Phase::Stable && afterReset.record.next==BankImage{});
		BootRecord confirming{};
		CHECK(!Policy::confirm(ready,old,both,b,true,confirming));
		CHECK(!Policy::confirm(trial,old,both,b,false,confirming));
		CHECK(!Policy::confirm(trial,old,both,a,true,confirming));
		CHECK(Policy::confirm(trial,old,both,b,true,confirming) && confirming.phase==Phase::Confirming);
		for(std::uint16_t n=0;n<=48;++n){
			const RollbackFloor floor{n,48};
			for(unsigned valid=0;valid<4;++valid){
				Banks checked{};
				if(valid&1){ checked[a.slot]=a; }
				if(valid&2){ checked[b.slot]=b; }
				const auto restart=Policy::boot(confirming,floor,checked);
				const auto expected=(!(valid&2) || n<23 || n>25)?Action::Stop:n==25?Action::Current:Action::ResolveFloor;
				CHECK(restart.action==expected);
				if(expected==Action::Current){
					CHECK(restart.record.current==b && restart.record.next==BankImage{} && restart.record.phase==Phase::Stable);
					CHECK(Policy::boot(restart.record,floor,checked).action==Action::Current);
				}
				if(expected==Action::ResolveFloor){ CHECK(restart.record.phase==Phase::Confirming && restart.record.next==b); }
				const bool safe=(valid&1) && n==23;
				for(auto r:{initial,ready,trial}){
					auto result=Policy::boot(r,floor,checked);
					const auto action=!safe?Action::Stop:r.phase==Phase::Prepared && valid==3?Action::TryOnce:Action::Current;
					CHECK(result.action==action);
					if(action==Action::Current){ CHECK(result.record.current==a); }
				}
				BootRecord result;
				CHECK(Policy::confirm(trial,floor,checked,b,true,result)==(safe && valid==3));
			}
		}
		for(unsigned i=0;i<10;++i){
			auto bad=ready;
			switch(i){
			case 0: bad.current.slot=2; break;
			case 1: bad.next.slot=255; break;
			case 2: bad.next.slot=a.slot; break;
			case 3: bad.next.version=a.version; break;
			case 4: bad.next.rollback=a.rollback; break;
			case 5: bad.next.rollback=48; break;
			case 6: bad.next.hash={}; break;
			case 7: bad.next.hash=a.hash; break;
			case 8: bad.phase=Phase::Stable; break;
			case 9: bad.phase=static_cast<Phase>(255); break;
			}
			CHECK(Policy::boot(bad,old,both).action==Action::Stop);
		}
		auto changed=both; changed[b.slot].hash[31]^=1;
		CHECK(Policy::boot(ready,old,changed).action==Action::Current);
		CHECK(Policy::boot(confirming,old,changed).action==Action::Stop);
		CHECK(!Policy::confirm(trial,old,changed,b,true,confirming));
		CHECK(Policy::boot(confirming,old,both).action==Action::Stop);
	}
}
}
int main(){ groups(); steps(); std::cout<<"RP2350 firmware version and A/B recovery PASS\n"; }
#endif
