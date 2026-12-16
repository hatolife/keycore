#include "runtime.hpp"
#include "manager_physical_approval.hpp"
#include "manager_secure_approval.hpp"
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
// Secureの走査境界。受信側が渡せるのは予約だけで、物理証拠はMasterで新しく採取する。
struct SecureBoard:Fixture {
	std::uint32_t usb=1,trust=1;
	bool captured=false,loseOnRead=false,fido=false,link=true;
	ManagerSecureApproval<SecureBoard> secure{access,owner,coordinator,*this};
	static constexpr auto https=ManagerTransport::VerifiedHttps;
	SecureBoard():Fixture(true){ map[18]=key(4); map[21]=key(5); }
	void reserveSecure(){ CHECK(coordinator.reserveEnrollment(1,https,now,true,target)); }
	bool secureReady() const{ return online && link && !fido; }
	std::uint32_t usbGeneration() const{ return usb; }
	std::uint32_t trustGeneration() const{ return trust; }
	void capture(std::uint32_t keys){ CHECK(keys==ConfigApprovalKeys); captured=true; master.requestLocalCapture(keys); }
	void releaseApproval(){ captured=false; master.requestLocalCapture(0); }
	bool takeApproval(std::uint32_t at,LocalPhysicalSample& sample){
		if(loseOnRead){ ++trust; }
		return master.takeLocalPhysical(at,sample);
	}
	bool remoteActive(std::uint32_t) const{ return Fixture::remoteActive; }
	bool idle(std::uint32_t at) const{ return master.inputsReleased(at,remoteReleased); }
	bool frame(std::uint32_t mask){
		secure.beforeScan(now);
		std::size_t row=0;
		master.scan(now,5,[&](std::size_t r){ row=r; },[&](std::size_t c){
			const auto id=MatrixMap[row*Cols+c]; return id!=Absent && (mask&(1u<<id))!=0;
		},[](std::size_t){});
		master.tick(now);
		const bool result=secure.afterScan(now); now+=5; return result;
	}
	void held(){
		for(unsigned i=0;i<8;++i){ CHECK(!frame(0)); }
		for(unsigned i=0;i<ConfigApprovalGesture.holdMs/5+5;++i){ CHECK(!frame(ConfigApprovalKeys)); }
		CHECK(captured && !master.reports().front() && master.report()==Report{});
	}
	unsigned releaseAll(){
		unsigned accepted=0; for(unsigned i=0;i<8;++i){ accepted+=frame(0); }
		return accepted;
	}
	std::uint64_t consume(){ return coordinator.beginEnrollment(target,https,now,true); }
};
void testSecureScan(){
	for(unsigned reason=0;reason<11;++reason){
		SecureBoard b; b.reserveSecure(); b.held();
		switch(reason){
		case 0: break;
		case 1: ++b.usb; break;
		case 2: ++b.trust; break;
		case 3: b.fido=true; break;
		case 4: b.link=false; break;
		case 5: b.Fixture::remoteActive=true; break;
		case 6: b.now+=10; break;
		case 7: b.loseOnRead=true; break;
		case 8: CHECK(b.secure.beforeScan(b.now)); break; // 対になる走査を落とす
		case 9: b.access.stop(); break;
		case 10: b.coordinator.invalidate(); b.reserveSecure(); break;
		}
		CHECK(b.releaseAll()==(reason?0u:1u));
		const auto id=b.consume(); CHECK(bool(id)==!reason);
		if(id){ CHECK(b.coordinator.finishWrite(id)); }
		CHECK(!b.frame(0) && !b.captured && !b.consume());
		if(reason==1 || reason==2 || reason==3 || reason==4 || reason==7 || reason==8){ CHECK(b.access.mode()==ManagerMode::Restricted); }
	}
	SecureBoard b; b.reserveSecure(); b.held(); CHECK(b.releaseAll()==1);
	++b.usb; CHECK(!b.frame(0) && !b.consume() && !b.captured);
	SecureBoard other;
	ManagerSecureApproval<SecureBoard> wrong(other.access,b.owner,other.coordinator,other);
	other.reserveSecure(); CHECK(!wrong.beforeScan(other.now) && !other.captured);
	CHECK(other.coordinator.reservationValid(other.target,other.now));
}
int main(){ testSecureScan(); testFresh(); testInvalidation(); testSecureScope(); std::cout<<"SS44 Manager physical approval PASS\n"; }
