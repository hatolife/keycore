#include "manager_cm_identity.hpp"
#include <keycore/manager_http_passkey_route.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using S=ManagerHttpStatus; using M=ManagerMode; using T=ManagerTransport;
struct Clock { std::uint32_t value=1; std::uint32_t operator()() const{ return value; } };
struct Provider {
	Clock& clock;
	ManagerWriteCoordinator& coordinator;
	std::uint64_t active=0,serial=0,revision=1;
	std::uint32_t count=2,attempts=0,deletes=0,delay=0;
	std::uint8_t ids[2][2]={{1,2},{3,4}},users[2]={'a','b'};
	ManagerPasskeyDisplay display[2]{};
	bool badRecord=false,doubleVisit=false;
	Provider(Clock& c,ManagerWriteCoordinator& coord):clock(c),coordinator(coord){ display[0].rp={9,"a.invalid"}; display[1].rp={9,"b.invalid"}; }
	void invalidate(){ active=0; }
	std::uint64_t grant() const{ return active; }
	bool authenticate(const std::uint8_t* pin,std::size_t size){
		CHECK(!coordinator.beginFido()); ++clock.value; ++attempts;
		if(size!=4 || std::memcmp(pin,"1234",4)!=0){ return false; }
		active=++serial; return true;
	}
	bool info(std::uint64_t grant,ManagerPasskeyInfo& out){
		CHECK(!coordinator.beginFido()); ++clock.value;
		if(!grant || grant!=active){ return false; } out={revision,count,8-count}; return true;
	}
	ManagerCmRecord row(std::uint32_t index){ return {display[index],ids[index],2,users+index,badRecord?65u:1u}; }
	template<class Visit> bool withRecord(std::uint64_t grant,std::uint32_t index,Visit visit){
		CHECK(!coordinator.beginFido()); ++clock.value;
		if(!grant || grant!=active || index>=count){ return false; }
		const bool ok=visit(row(index)); if(doubleVisit){ visit(row(index)); } return ok;
	}
	template<class Verify> bool erase(std::uint64_t grant,std::uint64_t expected,std::uint32_t index,Verify verify){
		CHECK(!coordinator.beginFido()); clock.value+=delay+1;
		if(!grant || grant!=active || revision!=expected || index>=count || !verify(row(index))){ return false; }
		for(auto i=index+1;i<count;++i){ std::memcpy(ids[i-1],ids[i],2); users[i-1]=users[i]; display[i-1]=display[i]; }
		--count; ++revision; ++deletes; return true;
	}
};
struct Fixture {
	ManagerAccess access{{true,true,false}};
	ManagerOwnerSession owner{access};
	ManagerWriteCoordinator coordinator{access,owner};
	Clock clock;
	Provider provider{clock,coordinator};
	ManagerCmSession<Provider> cm{access,owner,coordinator,provider};
	ManagerCmIdentity digest;
	using Backend=ManagerCmBackend<Provider,Clock,ManagerCmIdentity>;
	Backend backend{cm,provider,clock,digest};
	ManagerPasskeys<Backend> service{access,owner,coordinator,backend};
	ManagerPasskeyHttpRoute<Backend,ManagerCmSession<Provider>> route{access,owner,service,cm};
	ManagerHttpPeer peer{1,0,T::VerifiedHttps,true,1};
	std::uint8_t out[1032]{}; std::size_t written=0; char body[13]{};
	Fixture(){ CHECK(access.select(M::Secure,true)); peer.generation=access.generation(); login(); }
	void login(){ const auto a=owner.beginLogin(peer.channel,peer.transport,clock()); CHECK(a && owner.complete(peer.channel,a,true,clock())); }
	bool auth(const char* value="1234"){ return cm.authenticate(peer,reinterpret_cast<const std::uint8_t*>(value),std::strlen(value),[&](){ return clock(); }); }
	std::uint32_t session(){ return owner.sessionId(peer.channel,clock()); }
	S request(const char* path,std::size_t size=0){ return route.dispatch({true,{path,std::strlen(path)},{body,size}},peer,clock(),out,sizeof(out),written); }
	std::uint64_t number(unsigned n=8){ std::uint64_t v=0; for(unsigned i=0;i<n;++i){ v|=std::uint64_t(out[i])<<(8*i); } return v; }
	void set(std::uint64_t v){ std::memset(body,0,sizeof(body)); for(unsigned i=0;i<8;++i){ body[i]=static_cast<char>(v>>(8*i)); } }
	std::uint64_t open(){ CHECK(request("/api/v1/passkeys-open")==S::Ok && written==16 && route.permit(peer,clock())); return number(); }
	void read(std::uint64_t view){ set(view); CHECK(request("/api/v1/passkeys-read",12)==S::Ok && written==17 && route.permit(peer,clock())); }
	std::uint64_t prepare(){ const auto view=open(); read(view); body[12]=1; CHECK(request("/api/v1/passkeys-delete-prepare",13)==S::Ok && written==8); return number(); }
	void approve(std::uint64_t target){ set(target); CHECK(request("/api/v1/passkeys-delete-auth-begin",8)==S::Ok && written==4); CHECK(owner.complete(peer.channel,static_cast<std::uint32_t>(number(4)),true,clock()) && coordinator.physical(1,clock())); }
};
void testAuthorization(){
	Fixture f; CHECK(f.request("/api/v1/passkeys-open")==S::Denied && !f.written);
	const auto fid=f.coordinator.beginFido(); CHECK(fid && !f.auth() && !f.provider.attempts && f.coordinator.finishFido(fid));
	CHECK(!f.auth("9999") && f.provider.attempts==1 && f.request("/api/v1/passkeys-open")==S::Denied);
	CHECK(f.auth()); f.open(); const auto fid2=f.coordinator.beginFido(); CHECK(fid2 && f.coordinator.finishFido(fid2) && !f.route.permit(f.peer,f.clock()));
	CHECK(!f.provider.grant() && f.request("/api/v1/passkeys-open")==S::Denied && f.auth());
	const auto view=f.open(); f.read(view); const auto first=f.cm.lease(f.peer,f.session(),f.clock()); CHECK(first);
	CHECK(f.auth()); CHECK(f.cm.lease(f.peer,f.session(),f.clock())!=first && !f.route.permit(f.peer,f.clock()));
	f.set(view); CHECK(f.request("/api/v1/passkeys-read",12)==S::Denied);
	f.open(); f.provider.invalidate(); CHECK(!f.route.permit(f.peer,f.clock())); CHECK(f.request("/api/v1/passkeys-open")==S::Denied);
	CHECK(f.auth()); f.open(); f.owner.lock(); f.login(); CHECK(!f.route.permit(f.peer,f.clock()) && !f.provider.grant());
	CHECK(f.auth()); f.open(); f.route.channelClosed(f.peer.channel); CHECK(!f.route.permit(f.peer,f.clock()) && !f.provider.grant());
	f.login(); CHECK(f.auth()); f.open(); f.clock.value+=120000; CHECK(!f.route.permit(f.peer,f.clock()) && !f.provider.grant());
	CHECK(f.auth()); f.open(); CHECK(f.access.select(M::Basic,true)); CHECK(!f.route.permit(f.peer,f.clock()));
}
void testResponseConnection(){
	Fixture f; CHECK(f.auth()); f.open();
	auto other=f.peer; ++other.connection;
	CHECK(!f.route.permit(other,f.clock()) && !f.route.permit(f.peer,f.clock()));
	CHECK(f.auth()); f.peer.connection=0; CHECK(f.request("/api/v1/passkeys-open")==S::Denied && !f.written);
	f.peer.connection=3; f.open(); f.route.clearResponse(); CHECK(!f.route.permit(f.peer,f.clock()));
}
// 古いHTTP配送完了や失効検査で新しいCM世代を破棄しない。
void testSupersededResponse(){
	for(unsigned mode=0;mode<3;++mode){
		Fixture f; CHECK(f.auth()); f.open(); const auto before=f.cm.lease(f.peer,f.session(),f.clock()); CHECK(before && f.auth());
		const auto fresh=f.cm.lease(f.peer,f.session(),f.clock()); CHECK(fresh && fresh!=before);
		if(mode==0){ CHECK(!f.route.permit(f.peer,f.clock())); }
		else{ f.route.responseComplete(f.peer.connection,mode==1,f.clock()); }
		CHECK(f.cm.lease(f.peer,f.session(),f.clock())==fresh && f.provider.grant());
		f.open(); CHECK(f.route.permit(f.peer,f.clock())); f.route.responseComplete(f.peer.connection,false,f.clock()); CHECK(!f.provider.grant());
	}
}
void testDelete(){
	for(unsigned mode=0;mode<5;++mode){
		Fixture f; CHECK(f.auth()); const auto target=f.prepare(); f.approve(target);
		if(mode==1){ ++f.provider.revision; }
		if(mode==2){ f.provider.ids[0][0]=7; }
		if(mode==3){ f.provider.delay=30000; }
		if(mode==4){ f.provider.invalidate(); }
		const auto status=f.request("/api/v1/passkeys-delete-commit",8);
		CHECK((status==S::Ok)==(mode==0)); CHECK(f.provider.deletes==(mode==0?1u:0u));
		if(mode==0){ CHECK(f.provider.count==1 && f.provider.ids[0][0]==3 && f.route.permit(f.peer,f.clock())); }
		CHECK(f.request("/api/v1/passkeys-delete-commit",8)!=S::Ok && f.provider.deletes==(mode==0?1u:0u));
	}
}
void testInventorySelection(){
	using R=ManagerPasskeyResult;
	Fixture f; CHECK(f.auth()); const auto view=f.open(); f.read(view); unsigned calls=0;
	auto visit=[&](const ManagerCmRecord& row){ ++calls; CHECK(row.credentialSize==2 && row.credential[0]==1 && !f.coordinator.beginFido()); return true; };
	CHECK(f.route.inspectSelected(f.peer,view,1,f.clock(),visit)==R::Invalid && !calls);
	CHECK(f.route.inspectSelected(f.peer,view,0,f.clock(),visit)==R::Ok && calls==1);
	++f.provider.ids[0][0]; CHECK(f.route.inspectSelected(f.peer,view,0,f.clock(),visit)==R::Conflict && calls==1);
	--f.provider.ids[0][0]; const auto next=f.open(); f.read(next); CHECK(f.auth());
	CHECK(f.route.inspectSelected(f.peer,next,0,f.clock(),visit)==R::Denied && calls==1);
	const auto fresh=f.open(); f.read(fresh);
	CHECK(f.route.inspectSelected(f.peer,fresh,0,f.clock(),[&](const ManagerCmRecord&){ f.owner.lock(); return true; })==R::Conflict);
}
void testIdentity(){
	Fixture f; CHECK(f.auth()); const auto view=f.open(); f.set(view); f.provider.badRecord=true; CHECK(f.request("/api/v1/passkeys-read",12)==S::Conflict && !f.written);
	f.provider.badRecord=false; f.set(f.open()); f.provider.doubleVisit=true; CHECK(f.request("/api/v1/passkeys-read",12)==S::Conflict && !f.written);
	std::uint8_t a[32]{},b[32]{}; auto raw=f.provider.row(0); CHECK(f.digest(raw,a));
	const std::uint8_t expected[]={0x84,0xa9,0x88,0x70,0x1b,0x25,0x90,0xb7,0xc0,0x78,0xb4,0x27,0x12,0xa6,0xe3,0x3d,0xa8,0x68,0xab,0x0f,0x25,0x09,0x5d,0x6e,0xdd,0x4c,0x04,0x4b,0x12,0xc2,0x80,0xf2};
	CHECK(std::memcmp(a,expected,32)==0);
	++f.provider.ids[0][0]; CHECK(f.digest(raw,b) && std::memcmp(a,b,32)!=0);
	--f.provider.ids[0][0]; ++f.provider.users[0]; CHECK(f.digest(raw,b) && std::memcmp(a,b,32)!=0);
	--f.provider.users[0]; raw.display.rp.data[0]='c'; CHECK(f.digest(raw,b) && std::memcmp(a,b,32)!=0);
	raw.userSize=65; CHECK(!f.digest(raw,b)); for(auto v:b){ CHECK(!v); }
}
int main(){ testAuthorization(); testResponseConnection(); testSupersededResponse(); testDelete(); testInventorySelection(); testIdentity(); std::cout<<"manager CM backend tests PASS\n"; }
