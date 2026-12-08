#include <keycore/manager_http_owner_auth.hpp>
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
void testHttpAuth(){
	ManagerAccess access({true,true,false}); ManagerOwnerSession session(access); Store store; ManagerAttemptBudget<Store> budget(store,8);
	struct Provider {
		ManagerOwnerSession& session; ManagerAttemptBudget<Store>& budget;
		std::uint32_t now=100; bool live=true; unsigned verifications=0,closes=0;
		bool connected(const ManagerHttpPeer& p) const{ return live && p.channel==1; }
		std::uint32_t clock() const{ return now; }
		R authenticate(const ManagerHttpPeer& p,std::uint32_t id,const std::uint8_t* password,std::size_t size){
			return authenticateOwnerAttempt(session,budget,p.channel,id,[&](){ return now; },[&](std::uint64_t c){ return c==p.channel && connected(p); },[&](std::uint32_t generation){ ++verifications; CHECK(generation==7); return size==8 && std::memcmp(password,"testpass",8)==0?V::Match:V::Mismatch; });
		}
		void channelClosed(std::uint64_t channel){ ++closes; session.channelClosed(channel); }
	} provider{session,budget};
	ManagerHttpOwnerAuth<Provider> http(access,session,provider); const ManagerHttpRoute routes[]={http.route()}; ManagerHttpRouter<1> router(access,routes);
	ManagerHttpPeer peer{1,access.generation(),ManagerTransport::Http,true}; std::uint8_t out[4]{}; std::size_t written=0; using S=ManagerHttpStatus;
	auto send=[&](const char* path,const std::uint8_t* data,std::size_t size){ ++peer.connection; return router.dispatch({true,{path,std::strlen(path)},{reinterpret_cast<const char*>(data),size}},peer,provider.now,out,sizeof(out),written); };
	auto finish=[&](bool delivered){ return router.responseComplete(peer.connection,delivered,provider.now); };
	auto begin=[&](){ return send("/api/v1/owner-login-begin",nullptr,0); };
	auto id=[&](){ std::uint32_t v=0; for(unsigned i=0;i<4;++i){ v|=std::uint32_t(out[i])<<(8*i); } return v; };
	auto auth=[&](std::uint32_t value,bool correct=true){ std::uint8_t input[12]{}; for(unsigned i=0;i<4;++i){ input[i]=static_cast<std::uint8_t>(value>>(8*i)); } std::memcpy(input+4,correct?"testpass":"bad-pass",8); return send("/api/v1/owner-authenticate",input,sizeof(input)); };
	CHECK(access.select(ManagerMode::Basic,true)); peer.generation=access.generation(); CHECK(begin()==S::Denied && !written); finish(true); CHECK(!store.writes);
	CHECK(access.select(ManagerMode::Secure,true)); peer.generation=access.generation(); peer.transport=ManagerTransport::VerifiedHttps;
	CHECK(begin()==S::Ok && written==4); auto attempt=id(); CHECK(!finish(false) && !session.pendingAttempt(1,attempt,provider.now)); CHECK(auth(attempt)==S::Denied); finish(true); CHECK(!store.writes);
	CHECK(begin()==S::Ok && written==4); attempt=id(); CHECK(finish(true)); CHECK(auth(attempt,false)==S::Denied); finish(true); CHECK(store.record.remaining==7 && provider.verifications==1 && !session.authenticated(1,provider.now));
	CHECK(auth(attempt)==S::Denied); finish(true); CHECK(provider.verifications==1);
	CHECK(begin()==S::Ok && written==4); attempt=id(); CHECK(finish(true)); CHECK(auth(attempt)==S::Ok && !written && session.authenticated(1,provider.now)); CHECK(!finish(false) && !session.authenticated(1,provider.now));
	CHECK(begin()==S::Ok && written==4); attempt=id(); CHECK(finish(true)); CHECK(auth(attempt)==S::Ok && finish(true)); CHECK(session.authenticated(1,provider.now) && store.record.remaining==8);
	CHECK(begin()==S::Conflict); finish(true);
	attempt=session.beginReauth(1,O::DeletePasskey,42,provider.now); CHECK(attempt); CHECK(auth(attempt)==S::Ok && finish(true)); CHECK(session.admit(1,O::DeletePasskey,42,true,provider.now)); CHECK(!session.admit(1,O::DeletePasskey,42,true,provider.now));
	attempt=session.beginReauth(1,O::DeletePasskey,43,provider.now); CHECK(attempt); CHECK(auth(attempt)==S::Ok); const auto old=peer.connection; CHECK(!router.responseComplete(old-1,false,provider.now)); provider.live=false; CHECK(!router.permit(peer,provider.now) && !finish(true) && !session.authenticated(1,provider.now)); provider.live=true;
	// 操作別再認証の応答はログインが生存中でも、該当する許可が失効すれば配送しない。
	auto login=[&](){ CHECK(begin()==S::Ok && written==4); const auto challenge=id(); CHECK(finish(true)); CHECK(auth(challenge)==S::Ok && finish(true)); };
	login(); attempt=session.beginReauth(1,O::DeletePasskey,44,provider.now); CHECK(attempt && auth(attempt)==S::Ok && router.permit(peer,provider.now));
	provider.now+=30000; CHECK(session.authenticated(1,provider.now) && !router.permit(peer,provider.now) && !finish(true) && !session.authenticated(1,provider.now));
	login(); attempt=session.beginReauth(1,O::DeletePasskey,45,provider.now); CHECK(attempt && auth(attempt)==S::Ok);
	session.cancelReauth(1,O::DeletePasskey,45); CHECK(!router.permit(peer,provider.now) && !finish(true));
	login(); attempt=session.beginReauth(1,O::DeletePasskey,46,provider.now); CHECK(attempt && auth(attempt)==S::Ok);
	const auto replacement=session.beginReauth(1,O::DeletePasskey,47,provider.now); CHECK(replacement && session.complete(1,replacement,true,provider.now)); CHECK(!router.permit(peer,provider.now) && !finish(true) && !session.admit(1,O::DeletePasskey,47,true,provider.now));
	login(); attempt=session.beginReauth(1,O::DeletePasskey,48,provider.now); CHECK(attempt && auth(attempt)==S::Ok && session.admit(1,O::DeletePasskey,48,true,provider.now)); CHECK(!router.permit(peer,provider.now) && !finish(true));
	CHECK(begin()==S::Ok && written==4); attempt=id(); CHECK(finish(true)); CHECK(auth(attempt)==S::Ok && finish(true)); CHECK(send("/api/v1/owner-logout",nullptr,0)==S::Ok && finish(true) && !session.authenticated(1,provider.now));
	CHECK(begin()==S::Ok && written==4); attempt=id(); CHECK(finish(true)); router.channelClosed(1,provider.now); CHECK(!session.pendingAttempt(1,attempt,provider.now));
}
int main(){ testAuth(); testHttpAuth(); std::cout<<"manager owner authentication tests PASS\n"; }
