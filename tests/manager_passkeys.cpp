#include <keycore/manager_http_passkey_route.hpp>
#include <keycore/manager_http_owner_auth.hpp>
#include <keycore/manager_cm_session.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using R=ManagerPasskeyResult; using M=ManagerMode; using T=ManagerTransport; using K=ManagerWriteKind;
struct Backend {
	ManagerPasskeyInfo state{1,2,6};
	ManagerPasskeyRecord rows[2]{};
	ManagerWriteCoordinator* coordinator=nullptr;
	bool cm=true,failErase=false,ignoreErase=false;
	unsigned deletes=0;
	Backend(){ rows[0].display.rp={9,"a.invalid"}; rows[1].display.rp={9,"b.invalid"}; rows[0].identity[0]=1; rows[1].identity[0]=2; }
	std::uint32_t now(std::uint32_t fallback){ return fallback; }
	bool info(std::uint32_t session,ManagerPasskeyInfo& out){ if(!cm || !session){ return false; } out=state; return true; }
	bool read(std::uint32_t session,std::uint32_t i,ManagerPasskeyRecord& out){ if(!cm || !session || i>=state.existing){ return false; } CHECK(!coordinator->beginFido()); out=rows[i]; return true; }
	bool contains(std::uint32_t session,const std::uint8_t* identity,bool& found){ if(!cm || !session){ return false; } found=false; for(unsigned i=0;i<state.existing;++i){ if(std::memcmp(rows[i].identity,identity,32)==0){ found=true; } } return true; }
	template<class Permit> bool erase(std::uint32_t session,std::uint64_t revision,std::uint32_t i,const std::uint8_t* identity,Permit permit){
		CHECK(!coordinator->beginFido());
		if(!permit() || !cm || !session || revision!=state.revision || i>=state.existing || std::memcmp(rows[i].identity,identity,32)!=0){ return false; }
		++deletes; if(ignoreErase){ return true; }
		for(unsigned j=i+1;j<state.existing;++j){ rows[j-1]=rows[j]; }
		--state.existing; ++state.remaining; ++state.revision; return !failErase;
	}
};
struct Fixture {
	ManagerAccess access{{true,true,true}};
	ManagerOwnerSession owner{access};
	ManagerWriteCoordinator coordinator{access,owner};
	Backend backend;
	ManagerPasskeys<Backend> service{access,owner,coordinator,backend};
	ManagerPasskeyPeer peer{1,0,T::VerifiedHttps,true};
	std::uint32_t now=1;
	std::uint64_t event=0;
	ManagerPasskeyCatalog catalog{};
	ManagerPasskeyDisplay display{};
	Fixture(){ backend.coordinator=&coordinator; login(); }
	void login(){
		CHECK(access.select(M::Secure,true)); peer.generation=access.generation();
		const auto id=owner.beginLogin(peer.channel,peer.transport,now); CHECK(id && owner.complete(peer.channel,id,true,now));
	}
	std::uint64_t prepare(unsigned i=0){
		CHECK(service.open(peer,now,catalog)==R::Ok && catalog.existing==backend.state.existing);
		CHECK(service.read(peer,catalog.view,i,now,display)==R::Ok);
		std::uint64_t target=0; CHECK(service.prepare(peer,catalog.view,i,true,now,target)==R::Ok && target); return target;
	}
	void approve(std::uint64_t target,bool auth=true,bool physical=true){
		if(auth){ const auto id=service.beginReauth(peer,target,now); CHECK(id && owner.complete(peer.channel,id,true,now)); }
		if(physical){ CHECK(coordinator.physical(++event,now)); }
	}
};
void testDeletion(){
	Fixture f; const auto target=f.prepare(1); CHECK(f.display.rp==f.backend.rows[1].display.rp);
	f.approve(target); CHECK(f.service.commit(f.peer,target,f.now)==R::Ok && f.backend.deletes==1);
	CHECK(f.backend.state.existing==1 && f.backend.rows[0].identity[0]==1);
	CHECK(f.service.commit(f.peer,target,f.now)==R::Denied);
	CHECK(f.service.open(f.peer,f.now,f.catalog)==R::Ok && f.catalog.existing==1 && f.catalog.remaining==7);
	const auto last=f.prepare(); f.approve(last); CHECK(f.service.commit(f.peer,last,f.now)==R::Ok);
	CHECK(f.service.open(f.peer,f.now,f.catalog)==R::Ok && !f.catalog.existing && f.catalog.remaining==8);
	CHECK(f.service.read(f.peer,f.catalog.view,0,f.now,f.display)==R::Invalid);
}
void testAuthorization(){
	for(unsigned bits=0;bits<3;++bits){
		Fixture f; const auto target=f.prepare(); f.approve(target,bits&1,bits&2);
		CHECK(f.service.commit(f.peer,target,f.now)==R::Denied && !f.backend.deletes);
	}
	Fixture f; auto other=f.peer; other.channel=2;
	CHECK(f.service.open(other,f.now,f.catalog)==R::Denied);
	other=f.peer; other.transport=T::Http; CHECK(f.service.open(other,f.now,f.catalog)==R::Denied);
	other=f.peer; other.usbManagement=false; CHECK(f.service.open(other,f.now,f.catalog)==R::Denied);
	const auto target=f.prepare(); f.approve(target);
	other=f.peer; ++other.channel; CHECK(f.service.commit(other,target,f.now)==R::Denied);
	CHECK(f.service.commit(f.peer,target+1,f.now)==R::Denied && !f.backend.deletes);
	f.owner.lock(); f.login(); CHECK(f.service.commit(f.peer,target,f.now)==R::Denied && !f.backend.deletes);
	CHECK(f.access.select(M::Basic,true)); f.peer.generation=f.access.generation();
	CHECK(f.service.open(f.peer,f.now,f.catalog)==R::Denied);
}
void testConflictAndUnknown(){
	for(unsigned mode=0;mode<5;++mode){
		Fixture f; const auto target=f.prepare(); f.approve(target);
		if(mode==0){ ++f.backend.state.revision; }
		if(mode==1){ f.backend.rows[0].identity[0]=3; }
		if(mode==2){ f.backend.cm=false; }
		if(mode==3){ f.backend.failErase=true; }
		if(mode==4){ f.backend.ignoreErase=true; }
		auto expected=R::Conflict; if(mode>=3){ expected=R::Unknown; }
		CHECK(f.service.commit(f.peer,target,f.now)==expected);
		CHECK(f.backend.deletes==(mode>=3?1u:0u));
		CHECK(f.service.commit(f.peer,target,f.now)==R::Denied);
	}
}
void testSelectionAndFence(){
	Fixture f;
	CHECK(f.service.open(f.peer,f.now,f.catalog)==R::Ok);
	std::uint64_t target=0;
	CHECK(f.service.prepare(f.peer,f.catalog.view,0,true,f.now,target)==R::Invalid);
	CHECK(f.service.read(f.peer,f.catalog.view,0,f.now,f.display)==R::Ok);
	CHECK(f.service.prepare(f.peer,f.catalog.view,1,true,f.now,target)==R::Invalid);
	CHECK(f.service.read(f.peer,f.catalog.view,0,f.now,f.display)==R::Ok);
	CHECK(f.service.prepare(f.peer,f.catalog.view,0,false,f.now,target)==R::Invalid);
	target=f.prepare(); f.approve(target);
	auto fid=f.coordinator.beginFido(); CHECK(fid && f.coordinator.finishFido(fid));
	CHECK(f.service.commit(f.peer,target,f.now)==R::Denied && !f.backend.deletes);
	target=f.prepare(); f.approve(target); f.now+=30000;
	CHECK(f.service.commit(f.peer,target,f.now)==R::Denied && !f.backend.deletes);
	target=f.prepare(); f.approve(target); CHECK(f.service.cancel(f.peer,target,f.now)==R::Ok);
	CHECK(f.service.commit(f.peer,target,f.now)==R::Denied && !f.backend.deletes);
	target=f.prepare(); f.approve(target); f.service.channelClosed(f.peer.channel);
	CHECK(f.service.commit(f.peer,target,f.now)==R::Denied && !f.backend.deletes);
}
void testRead(){
	Fixture f; ManagerWriteTarget reservation{};
	CHECK(f.coordinator.reserveNew(K::Reset,f.peer.channel,f.peer.transport,f.now,reservation));
	CHECK(f.service.open(f.peer,f.now,f.catalog)==R::Busy);
	CHECK(f.coordinator.reservationValid(reservation,f.now) && f.coordinator.cancelReservation(reservation));
	auto fid=f.coordinator.beginFido(); CHECK(fid && f.service.open(f.peer,f.now,f.catalog)==R::Busy && f.coordinator.finishFido(fid));
	CHECK(f.service.open(f.peer,f.now,f.catalog)==R::Ok);
	const auto oldView=f.catalog.view; fid=f.coordinator.beginFido(); CHECK(fid && f.coordinator.finishFido(fid));
	CHECK(f.service.read(f.peer,oldView,0,f.now,f.display)==R::Denied);
	CHECK(f.service.open(f.peer,f.now,f.catalog)==R::Ok);
	++f.backend.state.revision; CHECK(f.service.read(f.peer,f.catalog.view,0,f.now,f.display)==R::Conflict && !f.display.rp.size);
	CHECK(f.service.open(f.peer,f.now,f.catalog)==R::Ok);
	f.backend.rows[0].display.rp={2,"\xc0\x80"}; CHECK(f.service.read(f.peer,f.catalog.view,0,f.now,f.display)==R::Conflict);
	f.backend.rows[0].display.rp={3,"\xe6\x97\xa5"};
	CHECK(f.service.open(f.peer,f.now,f.catalog)==R::Ok && f.service.read(f.peer,f.catalog.view,0,f.now,f.display)==R::Ok);
	f.now+=60000; CHECK(f.service.read(f.peer,f.catalog.view,0,f.now,f.display)==R::Denied);
}
void testCancelledReauth(){
	Fixture f; auto target=f.prepare(); const auto attempt=f.service.beginReauth(f.peer,target,f.now); CHECK(attempt);
	CHECK(f.service.cancel(f.peer,target,f.now)==R::Ok && !f.owner.pendingAttempt(f.peer.channel,attempt,f.now));
	CHECK(!f.owner.complete(f.peer.channel,attempt,true,f.now));
	target=f.prepare(); f.approve(target); CHECK(f.service.cancel(f.peer,target,f.now)==R::Ok);
	CHECK(!f.owner.admit(f.peer.channel,ManagerOperation::DeletePasskey,target,true,f.now));
	target=f.prepare(); f.approve(target); CHECK(f.service.commit(f.peer,target,f.now)==R::Ok);
}
void testHttp(){
	using H=ManagerHttpPasskeys<Backend>; using S=ManagerHttpStatus;
	CHECK(H::status(R::Ok)==S::Ok && H::status(R::Denied)==S::Denied && H::status(R::Busy)==S::Busy && H::status(R::Unavailable)==S::Busy);
	CHECK(H::status(R::Invalid)==S::Invalid && H::status(R::Conflict)==S::Conflict && H::status(R::Unknown)==S::Failed && H::status(R::Unsupported)==S::NotFound);
	CHECK(H::status(static_cast<R>(255))==S::Failed);
	Fixture f; ManagerHttpPasskeys<Backend> http(f.service);
	std::uint8_t out[1032]{}; char body[13]{}; std::size_t n=0;
	auto call=[&](const char* path,std::size_t size,std::size_t capacity=sizeof(out),bool post=true){
		return http.handle({post,{path,std::strlen(path)},{body,size}},f.peer,f.now,out,capacity,n);
	};
	auto readId=[](const std::uint8_t* p,unsigned count){ std::uint64_t v=0; for(unsigned i=0;i<count;++i){ v|=std::uint64_t(p[i])<<(8*i); } return v; };
	auto setId=[&](std::uint64_t id){ for(unsigned i=0;i<8;++i){ body[i]=static_cast<char>(id>>(8*i)); } };
	CHECK(call("/api/v1/passkeys-open",0,16,false)==R::Unsupported && !n);
	CHECK(call("/api/v1/passkeys-open",1)==R::Invalid && !n);
	CHECK(call("/api/v1/passkeys-open",0,15)==R::Invalid && !n);
	CHECK(call("/api/v1/passkeys-open",0)==R::Ok && n==16 && readId(out+8,4)==2 && readId(out+12,4)==6);
	const auto view=readId(out,8); CHECK(view); setId(view);
	CHECK(call("/api/v1/passkeys-read",11)==R::Invalid && !n);
	CHECK(call("/api/v1/passkeys-read",12,1031)==R::Invalid && !n);
	CHECK(call("/api/v1/passkeys-read",12)==R::Ok && n==17 && readId(out,2)==9 && std::memcmp(out+2,"a.invalid",9)==0);
	CHECK(readId(out+11,2)==0 && readId(out+13,2)==0 && readId(out+15,2)==0);
	CHECK(call("/api/v1/passkeys-delete-prepare",13)==R::Invalid && !n);
	body[12]=1; CHECK(call("/api/v1/passkeys-delete-prepare",13,7)==R::Invalid && !n);
	CHECK(call("/api/v1/passkeys-delete-prepare",13)==R::Ok && n==8);
	const auto target=readId(out,8); CHECK(target); setId(target);
	CHECK(call("/api/v1/passkeys-delete-auth-begin",8,3)==R::Invalid && !n);
	CHECK(call("/api/v1/passkeys-delete-auth-begin",8)==R::Ok && n==4);
	const auto attempt=static_cast<std::uint32_t>(readId(out,4)); CHECK(attempt && f.owner.complete(f.peer.channel,attempt,true,f.now));
	CHECK(f.coordinator.physical(1,f.now));
	CHECK(call("/api/v1/passkeys-delete-commit",9)==R::Invalid && !n && !f.backend.deletes);
	CHECK(call("/api/v1/passkeys-delete-commit",8)==R::Ok && !n && f.backend.deletes==1);
	CHECK(call("/api/v1/passkeys-delete-commit",8)==R::Denied && !n && f.backend.deletes==1);
	CHECK(call("/api/v1/passkeys-open",0)==R::Ok && n==16 && readId(out+8,4)==1);
	CHECK(call("/api/v1/raw-ctap",0)==R::Unsupported && !n);
	CHECK(f.access.select(M::Basic,true)); f.peer.generation=f.access.generation(); f.peer.transport=T::Http;
	CHECK(call("/api/v1/passkeys-open",0)==R::Denied && !n);
}
// 共通Router上でCM認証・対象別再認証・物理承認・配送失敗を一貫して扱う。
void testRouterDelivery(){
	using S=ManagerHttpStatus;
	for(unsigned mode=0;mode<8;++mode){
		Fixture f;
		// 実CMセッションは既存の独立権限実装を使用する。
		struct Provider {
			std::uint64_t active=0;
			void invalidate(){ active=0; }
			std::uint64_t grant() const{ return active; }
			bool authenticate(const std::uint8_t* pin,std::size_t size){ if(size!=4 || std::memcmp(pin,"1234",4)){ return false; } active=1; return true; }
		} provider;
		ManagerCmSession<Provider> cm(f.access,f.owner,f.coordinator,provider);
		ManagerPasskeyHttpRoute<Backend,decltype(cm)> route(f.access,f.owner,f.service,cm);
		struct Auth {
			Fixture& f;
			bool connected(const ManagerHttpPeer& p){ return p.channel==f.peer.channel; }
			std::uint32_t clock(){ return f.now; }
			ManagerAttemptResult authenticate(const ManagerHttpPeer& p,std::uint32_t id,const std::uint8_t* secret,std::size_t size){
				const auto ticket=f.coordinator.beginAuthentication(p.channel,p.transport,id,f.now); if(!ticket){ return ManagerAttemptResult::Busy; }
				const bool ok=size==8 && !std::memcmp(secret,"testpass",8) && f.owner.complete(p.channel,id,true,f.now);
				return f.coordinator.finishAuthentication(ticket,ok) && ok?ManagerAttemptResult::Accepted:ManagerAttemptResult::Denied;
			}
			void channelClosed(std::uint64_t c){ f.owner.channelClosed(c); }
		} auth{f};
		ManagerHttpOwnerAuth<Auth> httpAuth(f.access,f.owner,auth);
		const ManagerHttpRoute routes[]={route.route(),httpAuth.route()}; ManagerHttpRouter<2> router(f.access,routes);
		std::uint8_t out[1032]{},body[13]{}; std::size_t n=0;
		auto call=[&](const char* path,std::size_t size=0){ ++f.peer.connection; return router.dispatch({true,{path,std::strlen(path)},{reinterpret_cast<const char*>(body),size}},f.peer,f.now,out,sizeof(out),n); };
		auto finish=[&](bool ok=true){ return router.responseComplete(f.peer.connection,ok,f.now); };
		auto number=[&](unsigned count){ std::uint64_t v=0; for(unsigned i=0;i<count;++i){ v|=std::uint64_t(out[i])<<(8*i); } return v; };
		auto set=[&](std::uint64_t id){ std::memset(body,0,sizeof(body)); for(unsigned i=0;i<8;++i){ body[i]=static_cast<std::uint8_t>(id>>(8*i)); } };
		std::memcpy(body,"1234",4); CHECK(call("/api/v1/passkeys-cm-authenticate",4)==S::Ok);
		if(mode==1){ CHECK(!finish(false) && !provider.grant()); continue; }
		CHECK(finish()); CHECK(call("/api/v1/passkeys-open")==S::Ok && n==16); const auto view=number(8);
		if(mode==2){ f.now+=60000; CHECK(!router.permit(f.peer,f.now) && !finish() && !provider.grant()); continue; }
		CHECK(finish()); set(view); CHECK(call("/api/v1/passkeys-read",12)==S::Ok && finish()); body[12]=1;
		CHECK(call("/api/v1/passkeys-delete-prepare",13)==S::Ok && n==8); const auto target=number(8);
		if(mode==3){ CHECK(!finish(false) && !provider.grant() && !f.coordinator.physicalTarget(f.now).target); continue; }
		CHECK(finish()); set(target); CHECK(call("/api/v1/passkeys-delete-auth-begin",8)==S::Ok && n==4); const auto attempt=number(4);
		if(mode==4){ CHECK(!finish(false) && !f.owner.pendingAttempt(f.peer.channel,attempt,f.now) && !provider.grant()); continue; }
		if(mode==5){ f.owner.cancelReauth(f.peer.channel,ManagerOperation::DeletePasskey,target); CHECK(!router.permit(f.peer,f.now) && !finish() && !provider.grant()); continue; }
		CHECK(!router.responseComplete(f.peer.connection-1,false,f.now) && finish()); set(attempt); std::memcpy(body+4,"testpass",8);
		CHECK(call("/api/v1/owner-authenticate",12)==S::Ok && finish()); CHECK(f.coordinator.physical(1,f.now)); set(target);
		CHECK(call("/api/v1/passkeys-delete-commit",8)==S::Ok && f.backend.deletes==1);
		if(mode==6){ CHECK(!finish(false) && !provider.grant()); }else{ CHECK(finish()); }
		CHECK(call("/api/v1/passkeys-delete-commit",8)!=S::Ok && f.backend.deletes==1); finish();
		if(mode==7){ router.channelClosed(f.peer.channel,f.now); CHECK(!provider.grant() && !f.owner.authenticated(f.peer.channel,f.now)); }
	}
}
int main(){ testRouterDelivery(); testCancelledReauth(); testHttp(); testDeletion(); testAuthorization(); testConflictAndUnknown(); testSelectionAndFence(); testRead(); std::cout<<"manager passkey tests PASS\n"; }
