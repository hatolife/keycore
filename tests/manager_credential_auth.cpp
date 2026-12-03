#include <manager_credential_auth.hpp>
#include <cstdlib>
#include <cstring>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using R=ManagerAttemptResult;
struct Store {
	ManagerAttemptRecord record{7,1,8};
	unsigned writes=0, failAt=0;
	bool load(ManagerAttemptRecord& out){ out=record; return true; }
	bool replace(const ManagerAttemptRecord& old,const ManagerAttemptRecord& next){ if(++writes==failAt || !(record==old)){ return false; } record=next; return true; }
};
bool zero(const SecretBuffer<32>& b){ for(std::size_t i=0;i<b.size();++i){ if(b.data()[i]){ return false; } } return true; }
void testAuth(){
	const auto* password=reinterpret_cast<const std::uint8_t*>("test passphrase"); constexpr std::size_t length=15;
	ManagerCredential record; CHECK(createManagerCredential(record,7,ManagerKdfMin,password,length,[](std::uint8_t* p,std::size_t n){ for(std::size_t i=0;i<n;++i){ p[i]=static_cast<std::uint8_t>(i+1); } return true; }));
	ManagerAccess access({true,true,false}); ManagerOwnerSession session(access); Store store; ManagerAttemptBudget<Store> budget(store,8);
	std::uint32_t time=0; unsigned calls=0, disconnectAt=0; SecretBuffer<32> wrapping;
	auto now=[&](){ return time; }; auto connected=[&](std::uint64_t channel){ ++calls; return channel==1 && (!disconnectAt || calls<disconnectAt); };
	auto login=[&](){ return session.beginLogin(1,ManagerTransport::VerifiedHttps,time); };
	auto auth=[&](std::uint32_t id,std::size_t n){ calls=0; std::memset(wrapping.data(),0xff,32); return authenticateManagerCredential(session,budget,1,id,now,connected,record,password,n,&wrapping); };
	CHECK(auth(1,length)==R::Denied && zero(wrapping) && !store.writes);
	CHECK(access.select(ManagerMode::Secure,true)); auto id=login(); CHECK(id);
	CHECK(auth(id,length-1)==R::Rejected && zero(wrapping) && store.record.remaining==7 && !session.authenticated(1,time));
	id=login(); CHECK(auth(id,length)==R::Accepted && !zero(wrapping) && store.record.remaining==8 && session.authenticated(1,time));
	const auto total=calls;
	for(unsigned n=1;n<=total;++n){
		session.lock(); id=login(); disconnectAt=n;
		CHECK(auth(id,length)==R::Denied && zero(wrapping) && !session.authenticated(1,time)); disconnectAt=0;
	}
	session.lock(); id=login(); store.failAt=store.writes+2;
	CHECK(auth(id,length)==R::StorageError && zero(wrapping) && !session.authenticated(1,time));
}
int main(){ testAuth(); std::cout<<"manager credential authentication tests PASS\n"; }
