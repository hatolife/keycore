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
int main(){ testCoordinator(); testNoPhysical(); std::cout<<"manager write coordinator tests PASS\n"; }
