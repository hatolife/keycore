#include "runtime.hpp"
#include "manager_physical_approval.hpp"
#include <cstdlib>
#include <iostream>
using namespace ss44;
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
struct Fixture {
	std::array<Action,KeyCount*Layers> map{};
	Master master{map,100,10,30};
	ManagerAccess access;
	ManagerOwnerSession owner{access}; ManagerWriteCoordinator coordinator{access,owner};
	ManagerPhysicalApproval gate;
	ManagerWriteTarget target{};
	std::uint32_t now=0,raw=0;
	bool online=true,remoteActive=false,remoteReleased=true;
	Fixture(bool secure=false,ManagerPhysicalScope scope=ManagerPhysicalScope::SettingsOnly):access({true,secure,false}),gate(coordinator,{ConfigGestureKind::ChordHold,3,100,150},0x3fffffu,scope){ map[0]=key(4); map[1]=key(5); if(secure){ CHECK(access.select(ManagerMode::Secure,true)); }else{ CHECK(access.select(ManagerMode::Basic,true)); } }
	void reserve(ManagerWriteKind kind=ManagerWriteKind::Apply){ CHECK(coordinator.reserveNew(kind,1,ManagerTransport::Http,now,target)); }
	bool step(){
		master.requestLocalCapture(gate.beforeScan(now,online));
		std::size_t row=0;
		master.scan(now,5,[&](std::size_t r){ row=r; },[&](std::size_t c){ return (raw&(1u<<(row*Cols+c)))!=0; },[](std::size_t){});
		master.tick(now);
		LocalPhysicalSample sample{}; const bool valid=master.takeLocalPhysical(now,sample);
		const bool approved=gate.afterScan(now,online,valid?&sample:nullptr,master.inputsReleased(now,remoteReleased),remoteActive);
		now+=5; return approved;
	}
	void run(unsigned n){ for(unsigned i=0;i<n;++i){ CHECK(!step()); } }
	void drain(){ while(master.reports().front()){ master.reports().pop(); } }
	std::uint64_t commit(){ return coordinator.beginWrite(target,ManagerTransport::Http,now); }
	void hold(){ raw=0; run(8); raw=3; run(25); CHECK(!gate.approved()); }
	void release(){ raw=0; bool approved=false; for(unsigned i=0;i<8;++i){ if(step()){ CHECK(!approved); approved=true; } } CHECK(approved && gate.approved()); }
};
void testFresh(){
	Fixture f; f.raw=3; f.run(30); f.drain(); f.reserve(); f.run(30); CHECK(!f.gate.approved());
	f.raw=0; f.run(4); f.drain(); f.hold(); CHECK(f.master.report()==Report{} && !f.master.reports().front()); f.release();
	const auto id=f.commit(); CHECK(id && f.coordinator.finishWrite(id)); CHECK(!f.commit());
	f.reserve(ManagerWriteKind::Save); f.hold(); f.release(); CHECK(f.gate.approved()); const auto save=f.commit(); CHECK(save && f.coordinator.finishWrite(save));
}
void testInvalidation(){
	for(unsigned reason=0;reason<5;++reason){
		Fixture f; f.reserve(); f.hold();
		if(reason==0){ f.raw=1; f.run(2); f.raw=3; f.run(2); }
		if(reason==1){ f.now+=10; f.run(1); }
		if(reason==2){ f.online=false; f.run(1); }
		if(reason==3){ f.remoteActive=true; f.run(1); }
		if(reason==4){ f.coordinator.invalidate(); f.reserve(); }
		f.raw=0; f.run(8); CHECK(!f.commit());
	}
	Fixture f; f.reserve(); f.hold(); f.release(); f.raw=1; f.run(1); CHECK(!f.commit());
	Fixture g; g.reserve(); g.hold(); g.remoteReleased=false; g.raw=0; g.run(8); CHECK(!g.commit());
}
// 所有者未登録・復旧を含む物理承認は明示したSecure評価構成だけで捕捉する。
void testSecureScope(){
	using Kind=ManagerWriteKind; constexpr auto tls=ManagerTransport::VerifiedHttps;
	{
		Fixture f(true); CHECK(f.coordinator.reserveEnrollment(1,tls,f.now,true,f.target)); f.run(1);
		CHECK(!f.coordinator.reservationValid(f.target,f.now) && !f.coordinator.beginEnrollment(f.target,tls,f.now,true));
	}
	{
		Fixture f(false,ManagerPhysicalScope::Coordinator); CHECK(!f.coordinator.reserveEnrollment(1,tls,f.now,true,f.target));
	}
	for(bool recover:{false,true}){
		Fixture f(true,ManagerPhysicalScope::Coordinator);
		if(recover){ CHECK(f.coordinator.reserveRecovery(1,tls,f.now,true,f.target)); }
		else{ CHECK(f.coordinator.reserveEnrollment(1,tls,f.now,true,f.target)); }
		f.hold(); f.release(); CHECK(f.master.report()==Report{});
		std::uint64_t id=0; if(recover){ id=f.coordinator.beginRecovery(f.target,tls,f.now,true); }else{ id=f.coordinator.beginEnrollment(f.target,tls,f.now,true); }
		CHECK(id && f.coordinator.activeWritePermitted(f.now) && f.coordinator.finishWrite(id));
		CHECK(!f.coordinator.beginEnrollment(f.target,tls,f.now,true) && !f.coordinator.beginRecovery(f.target,tls,f.now,true));
	}
	for(const auto kind:{Kind::Reset,Kind::DeletePasskey,Kind::RequestOtpHidFresh,Kind::SetOtpBinding,Kind::UnlockOtpFeature,Kind::ImportBackup}){
		for(unsigned scenario=0;scenario<4;++scenario){
			Fixture f(true,ManagerPhysicalScope::Coordinator);
			const auto login=f.owner.beginLogin(1,tls,f.now); CHECK(login && f.owner.complete(1,login,true,f.now));
			CHECK(f.coordinator.reserveNew(kind,1,tls,f.now,f.target));
			if(scenario!=1){
				const auto attempt=f.coordinator.beginReauth(f.target,f.now); CHECK(attempt);
				const auto auth=f.coordinator.beginAuthentication(1,tls,attempt,f.now); CHECK(auth && f.owner.complete(1,attempt,true,f.now) && f.coordinator.finishAuthentication(auth,true));
			}
			if(scenario!=2){
				f.hold();
				if(scenario==3){ const auto ticket=f.coordinator.beginFido(); CHECK(ticket && f.coordinator.finishFido(ticket)); f.raw=0; f.run(8); }
				else{ f.release(); }
			}
			const auto id=f.coordinator.beginWrite(f.target,tls,f.now);
			if(scenario==0){ CHECK(id && f.coordinator.finishWrite(id)); }
			else{ CHECK(!id); }
			CHECK(!f.coordinator.beginWrite(f.target,tls,f.now));
		}
	}
}
int main(){ testFresh(); testInvalidation(); testSecureScope(); std::cout<<"SS44 Manager physical approval PASS\n"; }
