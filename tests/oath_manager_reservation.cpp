#include <manager_reservation.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
struct Lease {
	ManagerOwnerSession& owner;
	bool usesOwner(const ManagerAccess& access,const ManagerOwnerSession& expected) const{ return &owner==&expected && owner.usesAccess(access); }
	std::uint64_t value=1; std::uint64_t managerLease(std::uint64_t channel,std::uint32_t){ return channel==1?value:0; } };
int main(){
	ManagerAccess access({true,true,true}); ManagerOwnerSession owner(access); ManagerWriteCoordinator coordinator(access,owner); Lease lease{owner};
	OathManagerReservation<Lease> service(access,owner,coordinator,lease); std::uint32_t now=1; auto clock=[&](){ return now; };
	CHECK(access.select(ManagerMode::Basic,true)); ManagerHttpPeer p{1,access.generation(),ManagerTransport::Http,true,1};
	OathManagerRequest req{ManagerWriteKind::DeleteOtp,2,3,0,0,false}; CHECK(!service.prepare(p,req,nullptr,0,now));
	CHECK(access.select(ManagerMode::Secure,true)); p={1,access.generation(),ManagerTransport::VerifiedHttps,true,1};
	CHECK(!service.prepare(p,req,nullptr,0,now)); const auto login=owner.beginLogin(1,p.transport,++now); CHECK(login && owner.complete(1,login,true,++now));
	ManagerOwnerSession other(access); Lease mixed{other}; OathManagerReservation<Lease> rejected(access,owner,coordinator,mixed);
	CHECK(!rejected.prepare(p,req,nullptr,0,now));
	auto auth=[&](std::uint64_t id){ const auto attempt=service.beginReauth(p,id,++now); CHECK(attempt); const auto ticket=coordinator.beginAuthentication(p.channel,p.transport,attempt,++now); CHECK(ticket && owner.complete(p.channel,attempt,true,now) && coordinator.finishAuthentication(ticket,true)); };
	auto run=[&](std::uint64_t id){ return service.execute(p,id,clock,[&](const auto& r,const auto&,auto guard){ return r.id==3 && r.generation==2 && guard() && !coordinator.beginFido() && !coordinator.beginRead(now); }); };
	auto id=service.prepare(p,req,nullptr,0,++now); CHECK(id && !run(id));
	id=service.prepare(p,req,nullptr,0,++now); CHECK(id); auth(id); auto changed=p; changed.channel=2; CHECK(!service.execute(changed,id,clock,[](auto&,auto&,auto){ return true; })); req.id=4; CHECK(run(id)); CHECK(!run(id)); req.id=3;
	id=service.prepare(p,req,nullptr,0,++now); CHECK(id); auth(id); ++lease.value; CHECK(!run(id));
	id=service.prepare(p,req,nullptr,0,++now); CHECK(id); auth(id); const auto fido=coordinator.beginFido(); CHECK(fido && coordinator.finishFido(fido) && !run(id));
	id=service.prepare(p,req,nullptr,0,++now); CHECK(id); auth(id); now+=30000; CHECK(!run(id));
	OathManagerRequest hid{ManagerWriteKind::RequestOtpHidFresh,0,3,0,0,false}; id=service.prepare(p,hid,nullptr,0,++now); CHECK(id); auth(id); CHECK(!run(id));
	id=service.prepare(p,hid,nullptr,0,++now); CHECK(id); auth(id); const auto target=coordinator.physicalTarget(now); CHECK(target.target==id && coordinator.physicalFor(target,1,now)); CHECK(service.execute(p,id,clock,[](const auto& r,const auto&,auto guard){ return r.kind==ManagerWriteKind::RequestOtpHidFresh && guard(); }));
	SecretBuffer<OathRecordBytes> candidate; auto* bytes=candidate.data(); bytes[0]='K'; bytes[1]='C'; bytes[2]='O'; bytes[3]='A'; bytes[4]=1; bytes[7]=6; bytes[8]=30; bytes[10]=20; bytes[14]=1; bytes[288]='a'; bytes[544]=9;
	OathManagerRequest reg{ManagerWriteKind::RegisterOtp,2,0,0,0,false}; id=service.prepare(p,reg,bytes,candidate.size(),++now); CHECK(id); candidate.clear(); auth(id); CHECK(service.execute(p,id,clock,[&](const auto&,const auto& saved,auto guard){ CHECK(saved.data()[544]==9 && guard()); lease.value++; CHECK(!guard()); return true; })==false);
	id=service.prepare(p,req,nullptr,0,++now); CHECK(id); auth(id); CHECK(!service.execute(p,id,clock,[&](const auto&,const auto&,auto guard){ service.channelClosed(p.channel); return !guard(); }));
	std::cout<<"OATH manager reservation PASS\n";
}
