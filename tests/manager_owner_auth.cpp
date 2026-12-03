#include <keycore/manager_owner_auth.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using R=ManagerAttemptResult; using V=ManagerVerifyResult; using O=ManagerOperation;
struct Store {
	ManagerAttemptRecord record{7,1,8};
	unsigned writes=0, failAt=0;
	bool load(ManagerAttemptRecord& out){ out=record; return true; }
	bool replace(const ManagerAttemptRecord& old,const ManagerAttemptRecord& next){ if(++writes==failAt || !(record==old)){ return false; } record=next; return true; }
};
void testAuth(){
	ManagerAccess access({true,true,false}); ManagerOwnerSession session(access); Store store; ManagerAttemptBudget<Store> budget(store,8);
	std::uint32_t time=0; bool connected=true; unsigned calls=0;
	auto now=[&](){ return time; }; auto live=[&](std::uint64_t channel){ return connected && channel==1; };
	auto login=[&](){ return session.beginLogin(1,ManagerTransport::VerifiedHttps,time); };
	auto match=[&](std::uint32_t generation){ CHECK(generation==7); ++calls; return V::Match; };
	auto auth=[&](std::uint32_t id,auto verify){ return authenticateOwnerAttempt(session,budget,1,id,now,live,verify); };
	CHECK(!login() && auth(1,match)==R::Denied && !calls && !store.writes);
	CHECK(access.select(ManagerMode::Secure,true)); auto id=login(); CHECK(id);
	CHECK(auth(id+1,match)==R::Denied && !store.writes);
	CHECK(auth(id,[](std::uint32_t){ return V::Mismatch; })==R::Rejected && store.record.remaining==7 && !session.authenticated(1,time));
	CHECK(auth(id,match)==R::Denied && !calls);
	id=login(); CHECK(auth(id,match)==R::Accepted && calls==1 && store.record.remaining==8 && session.authenticated(1,time));
	id=session.beginReauth(1,O::DeletePasskey,42,time); CHECK(id);
	CHECK(auth(id,match)==R::Accepted && !session.admit(1,O::DeletePasskey,42,false,time) && !session.admit(1,O::DeletePasskey,42,true,time));
	id=session.beginReauth(1,O::DeletePasskey,42,time); CHECK(id);
	CHECK(auth(id,match)==R::Accepted && session.admit(1,O::DeletePasskey,42,true,time) && !session.admit(1,O::DeletePasskey,42,true,time));
	id=session.beginReauth(1,O::DeletePasskey,42,time); CHECK(id);
	CHECK(auth(id,[&](std::uint32_t){ session.channelClosed(1); return V::Match; })==R::Denied && store.record.remaining==7 && !session.authenticated(1,time));
	id=login(); CHECK(id); CHECK(auth(id,[&](std::uint32_t){ time+=120000; return V::Match; })==R::Denied && store.record.remaining==6 && !session.authenticated(1,time));
	id=login(); CHECK(id); CHECK(auth(id,[&](std::uint32_t){ access.stop(); return V::Match; })==R::Denied && store.record.remaining==5 && !session.authenticated(1,time));
	CHECK(access.select(ManagerMode::Secure,true)); id=login(); CHECK(id);
	CHECK(auth(id,[&](std::uint32_t){ connected=false; return V::Match; })==R::Denied && store.record.remaining==4 && !session.authenticated(1,time));
	connected=true; id=login(); CHECK(id); store.failAt=store.writes+2;
	CHECK(auth(id,match)==R::StorageError && store.record.remaining==3 && !session.authenticated(1,time));
}
int main(){ testAuth(); std::cout<<"manager owner authentication tests PASS\n"; }
