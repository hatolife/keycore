#include <keycore/manager_write_coordinator.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
void testPhysicalOtp(){
	ManagerAccess access({true,true,false}); ManagerOwnerSession owner(access); ManagerWriteCoordinator coordinator(access,owner);
	std::uint32_t t=100; bool allowed=true; unsigned uses=0;
	const auto now=[&](){ return t; }; const auto permit=[&](){ return allowed; };
	const auto use=[&](auto guard){ CHECK(guard() && coordinator.activeWritePermitted(t) && coordinator.writeActive()); CHECK(!coordinator.beginFido() && !coordinator.beginRead(t) && !coordinator.physicalOtpAvailable(t)); ++uses; return true; };
	CHECK(!coordinator.withPhysicalOtp(now,permit,use)); CHECK(access.select(ManagerMode::Basic,true)); CHECK(!coordinator.withPhysicalOtp(now,permit,use));
	CHECK(access.select(ManagerMode::Secure,true)); CHECK(!owner.authenticated(1,t)); CHECK(coordinator.withPhysicalOtp(now,permit,use) && uses==1 && !coordinator.writeActive());
	allowed=false; CHECK(!coordinator.withPhysicalOtp(now,permit,use) && uses==1); allowed=true;
	const auto fido=coordinator.beginFido(); CHECK(fido && !coordinator.withPhysicalOtp(now,permit,use) && coordinator.finishFido(fido));
	const auto login=owner.beginLogin(1,ManagerTransport::VerifiedHttps,t); CHECK(login && owner.complete(1,login,true,t));
	ManagerWriteTarget target; CHECK(coordinator.reserveNew(ManagerWriteKind::Save,1,ManagerTransport::VerifiedHttps,t,target));
	CHECK(!coordinator.withPhysicalOtp(now,permit,use) && coordinator.reservationValid(target,t) && coordinator.cancelReservation(target));
	CHECK(!coordinator.withPhysicalOtp(now,permit,[&](auto guard){ CHECK(guard()); allowed=false; CHECK(!coordinator.activeWritePermitted(t)); allowed=true; CHECK(!guard()); CHECK(!coordinator.beginFido()); return true; }));
	CHECK(!coordinator.writeActive() && coordinator.withPhysicalOtp(now,permit,use) && uses==2);
	CHECK(!coordinator.withPhysicalOtp(now,permit,[&](auto guard){ CHECK(guard()); t+=30000; CHECK(!guard()); return true; }));
	CHECK(!coordinator.withPhysicalOtp(now,permit,[&](auto guard){ CHECK(guard()); CHECK(access.select(ManagerMode::Basic,true)); CHECK(!guard()); return true; }));
	CHECK(!coordinator.writeActive() && !coordinator.activeWritePermitted(t)); CHECK(access.select(ManagerMode::Secure,true)); CHECK(coordinator.withPhysicalOtp(now,permit,use) && uses==3);
}
int main(){ testPhysicalOtp(); std::cout<<"physical OTP fence PASS\n"; }
