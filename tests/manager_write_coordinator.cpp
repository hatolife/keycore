#include <keycore/manager_write_coordinator.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using M=ManagerMode; using T=ManagerTransport; using K=ManagerWriteKind; using A=ManagerSettingApproval;
void testCoordinator(){
	ManagerAccess access({true,true,true},{true,A::Physical,A::Both}); ManagerOwnerSession owner(access); ManagerWriteCoordinator c(access,owner);
	std::uint32_t now=100; ManagerWriteTarget t{access.generation(),1,1,K::Apply};
	CHECK(!c.reserve(t,T::Http,now)); CHECK(access.select(M::Basic,true)); t.generation=access.generation();
	CHECK(!c.reserve(t,T::ConfigHid,now)); CHECK(c.reserve(t,T::Http,now)); CHECK(c.physical(1,now)); CHECK(!c.beginWrite(t,T::ConfigHid,now)); CHECK(!c.reserve(t,T::Http,now));
	++t.target; CHECK(c.reserve(t,T::Http,now)); CHECK(c.physical(2,now)); auto id=c.beginWrite(t,T::Http,now); CHECK(id && c.canContinue(id,now)); CHECK(!c.beginWrite(t,T::Http,now) && c.canContinue(id,now)); CHECK(!c.beginFido()); CHECK(c.finishWrite(id));
	t.kind=K::Save; ++t.target; CHECK(!c.reserve(t,T::Http,now)); CHECK(access.select(M::Secure,true)); t.generation=access.generation();
	CHECK(!c.reserve(t,T::VerifiedHttps,now)); auto login=owner.beginLogin(1,T::VerifiedHttps,now); CHECK(login && owner.complete(1,login,true,now));
	CHECK(!c.reserve(t,T::ConfigHid,now)); CHECK(c.reserve(t,T::VerifiedHttps,now)); CHECK(c.physical(3,now)); CHECK(!c.beginWrite(t,T::VerifiedHttps,now));
	++t.target; CHECK(c.reserve(t,T::VerifiedHttps,now)); auto auth=c.beginReauth(t,now); CHECK(auth && owner.complete(1,auth,true,now)); CHECK(c.physical(4,now));
	auto fid=c.beginFido(); CHECK(fid && !c.beginWrite(t,T::VerifiedHttps,now)); CHECK(c.finishFido(fid)); CHECK(!c.reserve(t,T::VerifiedHttps,now));
	++t.target; CHECK(c.reserve(t,T::VerifiedHttps,now)); auth=c.beginReauth(t,now); CHECK(auth && owner.complete(1,auth,true,now)); CHECK(c.physical(5,now));
	id=c.beginWrite(t,T::VerifiedHttps,now); CHECK(id && c.canContinue(id,now)); owner.lock(); CHECK(!c.canContinue(id,now) && !c.beginFido()); CHECK(c.finishWrite(id));
	login=owner.beginLogin(1,T::VerifiedHttps,now); CHECK(login && owner.complete(1,login,true,now)); t.kind=K::Apply; ++t.target; CHECK(c.reserve(t,T::VerifiedHttps,now)); CHECK(c.physical(6,now));
	owner.lock(); login=owner.beginLogin(1,T::VerifiedHttps,now); CHECK(login && owner.complete(1,login,true,now)); CHECK(!c.beginWrite(t,T::VerifiedHttps,now));
	++t.target; CHECK(c.reserve(t,T::VerifiedHttps,now)); CHECK(c.physical(7,now)); id=c.beginWrite(t,T::VerifiedHttps,now); CHECK(id); c.channelClosed(1); CHECK(!c.canContinue(id,now)); CHECK(c.finishWrite(id));
}
void testNoPhysical(){
	ManagerAccess access({true,true,false},{false,A::Session,A::Reauthenticate}); ManagerOwnerSession owner(access); ManagerWriteCoordinator c(access,owner);
	std::uint32_t now=1; CHECK(access.select(M::Basic,true)); ManagerWriteTarget t{access.generation(),1,1,K::Apply}; CHECK(!c.reserve(t,T::Http,now));
	CHECK(access.select(M::Secure,true)); t.generation=access.generation(); auto login=owner.beginLogin(1,T::VerifiedHttps,now); CHECK(login && owner.complete(1,login,true,now));
	CHECK(c.reserve(t,T::VerifiedHttps,now)); auto id=c.beginWrite(t,T::VerifiedHttps,now); CHECK(id && c.finishWrite(id));
	t.kind=K::Save; ++t.target; CHECK(c.reserve(t,T::VerifiedHttps,now)); auto auth=c.beginReauth(t,now); CHECK(auth && owner.complete(1,auth,true,now));
	id=c.beginWrite(t,T::VerifiedHttps,now); CHECK(id && c.finishWrite(id)); CHECK(!c.reserve(t,T::VerifiedHttps,now));
	t.kind=K::Reset; ++t.target; CHECK(c.reserve(t,T::VerifiedHttps,now)); auth=c.beginReauth(t,now); CHECK(auth && owner.complete(1,auth,true,now)); CHECK(!c.beginWrite(t,T::VerifiedHttps,now));
}
void testReauthCancellation(){
	using O=ManagerOperation;
	for(unsigned reason=0;reason<7;++reason){ for(bool verified:{false,true}){
		ManagerAccess access({true,true,false},{true,A::Physical,A::Both}); ManagerOwnerSession owner(access); ManagerWriteCoordinator c(access,owner);
		std::uint32_t now=1; CHECK(access.select(M::Secure,true)); const auto login=owner.beginLogin(1,T::VerifiedHttps,now); CHECK(login && owner.complete(1,login,true,now));
		ManagerWriteTarget t; CHECK(c.reserveNew(K::Save,1,T::VerifiedHttps,now,t)); const auto attempt=c.beginReauth(t,now); CHECK(attempt);
		if(verified){ CHECK(owner.complete(1,attempt,true,now)); }
		switch(reason){
		case 0: CHECK(c.cancelReservation(t)); break;
		case 1: { const auto id=c.beginFido(); CHECK(id && c.finishFido(id)); break; }
		case 2: now+=30000; CHECK(!c.reservationValid(t,now)); break;
		case 3: c.invalidate(); break;
		case 4: CHECK(!c.beginWrite(t,T::VerifiedHttps,now)); break;
		case 5: CHECK(!c.beginWrite(t,T::Http,now)); break;
		case 6: CHECK(c.physical(1,now)); if(verified){ const auto id=c.beginWrite(t,T::VerifiedHttps,now); CHECK(id && c.finishWrite(id)); }else{ CHECK(!c.beginWrite(t,T::VerifiedHttps,now)); } break;
		}
		CHECK(owner.authenticated(1,now)); CHECK(!owner.pendingAttempt(1,attempt,now)); CHECK(!owner.complete(1,attempt,true,now));
		CHECK(!owner.admit(1,O::SaveKeymap,t.target,true,now));
		ManagerWriteTarget next; CHECK(c.reserveNew(K::Save,1,T::VerifiedHttps,now,next) && next.target!=t.target);
		const auto again=c.beginReauth(next,now); CHECK(again && owner.complete(1,again,true,now) && c.physical(2,now));
		const auto id=c.beginWrite(next,T::VerifiedHttps,now); CHECK(id && c.finishWrite(id));
	} }
	ManagerAccess access({true,true,false}); ManagerOwnerSession owner(access); ManagerWriteCoordinator c(access,owner);
	CHECK(access.select(M::Secure,true)); const auto login=owner.beginLogin(1,T::VerifiedHttps,1); CHECK(login && owner.complete(1,login,true,1));
	ManagerWriteTarget t; CHECK(c.reserveNew(K::Apply,1,T::VerifiedHttps,1,t));
	const auto unrelated=owner.beginReauth(1,O::ChangeOwnerAuthentication,100,1); CHECK(unrelated && c.cancelReservation(t) && owner.pendingAttempt(1,unrelated,1));
}
void testHidRoute(){
	ManagerAccess access({true,false,false,T::ConfigHid}); ManagerOwnerSession owner(access); ManagerWriteCoordinator c(access,owner);
	CHECK(access.select(M::Basic,true)); ManagerWriteTarget t; CHECK(!c.reserveNew(K::Apply,1,T::Http,1,t)); CHECK(c.reserveNew(K::Apply,1,T::ConfigHid,1,t));
	CHECK(c.physical(1,1)); const auto id=c.beginWrite(t,T::ConfigHid,1); CHECK(id && !c.beginFido() && c.canContinue(id,1)); CHECK(c.finishWrite(id));
}
void testEnrollmentFence(){
	ManagerAccess access({true,true,false},{false,A::Session,A::Session}); ManagerOwnerSession owner(access); ManagerWriteCoordinator c(access,owner);
	std::uint32_t now=100; ManagerWriteTarget t{};
	CHECK(!c.reserveEnrollment(1,T::VerifiedHttps,now,true,t)); CHECK(access.select(M::Basic,true)); CHECK(!c.reserveEnrollment(1,T::Http,now,true,t));
	CHECK(access.select(M::Secure,true)); CHECK(!c.reserveEnrollment(1,T::Http,now,true,t) && !c.reserveEnrollment(1,T::VerifiedHttps,now,false,t));
	CHECK(!c.reserveNew(K::EnrollOwner,1,T::VerifiedHttps,now,t) && !c.reserveNew(K::Apply,1,T::VerifiedHttps,now,t));
	CHECK(c.reserveEnrollment(1,T::VerifiedHttps,now,true,t) && c.physicalTarget(now)==t && !c.beginRead(now) && !c.beginReauth(t,now));
	CHECK(!c.beginWrite(t,T::VerifiedHttps,now) && c.reservationValid(t,now)); CHECK(!c.beginEnrollment(t,T::VerifiedHttps,now,true));
	CHECK(c.reserveEnrollment(1,T::VerifiedHttps,now,true,t) && c.physical(1,now)); CHECK(!c.beginEnrollment(t,T::VerifiedHttps,now,false));
	CHECK(c.reserveEnrollment(1,T::VerifiedHttps,now,true,t) && c.physical(2,now)); auto wrong=t; ++wrong.channel;
	CHECK(!c.beginEnrollment(wrong,T::VerifiedHttps,now,true) && c.reservationValid(t,now)); auto id=c.beginEnrollment(t,T::VerifiedHttps,now,true);
	CHECK(id && c.canContinue(id,now) && !c.beginFido() && !c.beginRead(now) && !c.beginEnrollment(t,T::VerifiedHttps,now,true));
	CHECK(c.finishWrite(id) && !c.beginEnrollment(t,T::VerifiedHttps,now,true));
	CHECK(c.reserveEnrollment(1,T::VerifiedHttps,now,true,t) && !c.physical(2,now)); const auto fid=c.beginFido(); CHECK(fid && c.finishFido(fid) && !c.beginEnrollment(t,T::VerifiedHttps,now,true));
	CHECK(c.reserveEnrollment(1,T::VerifiedHttps,now,true,t) && c.physical(3,now)); id=c.beginEnrollment(t,T::VerifiedHttps,now,true); CHECK(id);
	c.channelClosed(1); CHECK(!c.canContinue(id,now) && !c.beginFido() && c.finishWrite(id));
	CHECK(c.reserveEnrollment(1,T::VerifiedHttps,now,true,t) && c.physical(4,now)); now+=30000; CHECK(!c.beginEnrollment(t,T::VerifiedHttps,now,true));
	CHECK(c.reserveEnrollment(1,T::VerifiedHttps,now,true,t) && c.physical(5,now)); CHECK(access.select(M::Basic,true)); CHECK(!c.beginEnrollment(t,T::VerifiedHttps,now,true));
}
void testAuthenticationFence(){
	ManagerAccess access({true,true,false}); ManagerOwnerSession owner(access); ManagerWriteCoordinator c(access,owner); std::uint32_t now=10;
	CHECK(access.select(M::Secure,true)); auto attempt=owner.beginLogin(1,T::VerifiedHttps,now); CHECK(attempt);
	ManagerWriteTarget t{}; CHECK(!c.reserveNew(K::AuthenticateOwner,1,T::VerifiedHttps,now,t));
	CHECK(!c.beginAuthentication(2,T::VerifiedHttps,attempt,now) && !c.beginAuthentication(1,T::Http,attempt,now) && !c.beginAuthentication(1,T::VerifiedHttps,attempt+1,now));
	const auto fid=c.beginFido(); CHECK(fid && !c.beginAuthentication(1,T::VerifiedHttps,attempt,now) && c.finishFido(fid));
	CHECK(c.reserveEnrollment(1,T::VerifiedHttps,now,true,t) && !c.beginAuthentication(1,T::VerifiedHttps,attempt,now) && c.cancelReservation(t));
	auto id=c.beginAuthentication(1,T::VerifiedHttps,attempt,now); CHECK(id && c.canContinue(id,now) && !c.physicalTarget(now).target && !c.beginFido() && !c.beginRead(now));
	CHECK(!c.reserveNew(K::Apply,1,T::VerifiedHttps,now,t) && !c.beginAuthentication(1,T::VerifiedHttps,attempt,now));
	CHECK(owner.complete(1,attempt,true,now) && c.canContinue(id,now) && c.finishWrite(id)); CHECK(!c.beginAuthentication(1,T::VerifiedHttps,attempt,now));
	attempt=owner.beginReauth(1,ManagerOperation::UnlockVault,1,now); CHECK(attempt); id=c.beginAuthentication(1,T::VerifiedHttps,attempt,now); CHECK(id);
	c.channelClosed(1); CHECK(!c.canContinue(id,now) && !c.beginFido() && c.finishWrite(id));
}
void testReservedAuthentication(){
	ManagerAccess access({true,true,false},{true,A::Physical,A::Both}); ManagerOwnerSession owner(access); ManagerWriteCoordinator c(access,owner); std::uint32_t now=10;
	CHECK(access.select(M::Secure,true)); const auto login=owner.beginLogin(1,T::VerifiedHttps,now); CHECK(login && owner.complete(1,login,true,now));
	ManagerWriteTarget t{}; CHECK(c.reserveNew(K::Save,1,T::VerifiedHttps,now,t) && c.physical(1,now));
	const auto unrelated=owner.beginReauth(1,ManagerOperation::UnlockVault,99,now); CHECK(unrelated && !c.beginAuthentication(1,T::VerifiedHttps,unrelated,now)); owner.cancelReauth(1,ManagerOperation::UnlockVault,99);
	auto attempt=c.beginReauth(t,now); CHECK(attempt && !c.beginAuthentication(2,T::VerifiedHttps,attempt,now) && !c.beginAuthentication(1,T::Http,attempt,now));
	auto id=c.beginAuthentication(1,T::VerifiedHttps,attempt,now); CHECK(id && c.canContinue(id,now) && !c.beginFido() && !c.beginRead(now) && !c.beginWrite(t,T::VerifiedHttps,now) && !c.physicalTarget(now).target);
	CHECK(owner.complete(1,attempt,true,now) && c.finishAuthentication(id,true) && c.reservationValid(t,now));
	id=c.beginWrite(t,T::VerifiedHttps,now); CHECK(id && c.finishWrite(id) && !c.beginWrite(t,T::VerifiedHttps,now));
	CHECK(c.reserveNew(K::Save,1,T::VerifiedHttps,now,t) && c.physical(2,now)); attempt=c.beginReauth(t,now); CHECK(attempt); id=c.beginAuthentication(1,T::VerifiedHttps,attempt,now);
	CHECK(id && !owner.complete(1,attempt,false,now) && c.finishAuthentication(id,false) && !c.reservationValid(t,now) && !c.beginWrite(t,T::VerifiedHttps,now));
	CHECK(c.reserveNew(K::Save,1,T::VerifiedHttps,now,t) && c.physical(3,now)); attempt=c.beginReauth(t,now); id=c.beginAuthentication(1,T::VerifiedHttps,attempt,now); CHECK(id);
	now+=30000; CHECK(!c.canContinue(id,now) && !c.beginFido() && c.finishAuthentication(id,false) && !c.reservationValid(t,now));
}
int main(){ testReservedAuthentication(); testAuthenticationFence(); testEnrollmentFence(); testCoordinator(); testNoPhysical(); testReauthCancellation(); testHidRoute(); std::cout<<"manager write coordinator tests PASS\n"; }
