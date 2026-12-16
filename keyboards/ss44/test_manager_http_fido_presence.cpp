#include "manager_http_fido_presence.hpp"
#include <keycore/manager_config_approval.hpp>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <algorithm>
using namespace keycore;
using namespace ss44;
namespace {
using T=ManagerTransport;
using H=ManagerHttpStatus;
using M=ManagerMode;
unsigned applied=0;
std::uint32_t settingKeys=ConfigApprovalKeys;
bool apply(const FidoPresenceConfig&){ ++applied; return true; }
bool accepts(const FidoPresenceConfig& p){ return p.valid(settingKeys); }
struct Port {
	std::uint32_t now=10;
	bool trusted=true, quiet=true;
	bool secureReady(){ return trusted; }
	bool idle(std::uint32_t){ return quiet; }
	std::uint32_t clock(){ return now; }
};
struct Fixture {
	ManagerAccess access{{true,true,true}};
	ManagerOwnerSession owner{access};
	ManagerWriteCoordinator coordinator{access,owner};
	FidoPresenceSettings settings{access,apply,accepts};
	ManagerFidoPresence service{settings,coordinator};
	Port port;
	ManagerHttpFidoPresence<Port> http{access,owner,service,port};
	const ManagerHttpRoute routes[1]{http.route()};
	ManagerHttpRouter<1> router{access,routes};
	ManagerHttpPeer peer{1,0,T::VerifiedHttps,true,0};
	FidoPresenceRecord record{};
	std::array<std::uint8_t,16> out{};
	std::array<std::uint8_t,8> target{};
	std::size_t n=0;
	Fixture(){ applied=0; settingKeys=ConfigApprovalKeys; assert(encodeFidoPresence(record,{{PresenceMode::Key,1,0}},settingKeys)); }
	void login(){ assert(access.select(M::Secure,true)); peer.generation=access.generation(); auto id=owner.beginLogin(peer.channel,peer.transport,port.now); assert(id && owner.complete(peer.channel,id,true,port.now)); }
	H request(const char* path,const std::uint8_t* body=nullptr,std::size_t size=0,std::size_t cap=16){ ++peer.connection; return router.dispatch({true,{path,std::strlen(path)},{reinterpret_cast<const char*>(body),size}},peer,port.now,out.data(),cap,n); }
	bool complete(bool ok=true){ return router.responseComplete(peer.connection,ok,port.now); }
	std::uint64_t number(unsigned count){ std::uint64_t v=0; for(unsigned i=0;i<count;++i){ v|=std::uint64_t(out[i])<<(8*i); } return v; }
	void prepare(){ assert(request("/api/v1/fido-presence-prepare",record.data(),record.size())==H::Ok && n==8 && number(8)); std::copy_n(out.data(),8,target.data()); assert(complete()); }
	void grant(){ assert(request("/api/v1/fido-presence-auth-begin",target.data(),8)==H::Ok && n==4); const auto id=static_cast<std::uint32_t>(number(4)); assert(id && complete()); const auto ticket=coordinator.beginAuthentication(peer.channel,peer.transport,id,port.now); assert(ticket && owner.complete(peer.channel,id,true,port.now) && coordinator.finishAuthentication(ticket,true)); }
	H queue(){ return request("/api/v1/fido-presence-commit",target.data(),8); }
};
void testNormal(){
	Fixture f; f.login();
	assert(f.request("/api/v1/fido-presence-read")==H::Ok && f.n==16 && f.complete());
	FidoPresenceConfig p; assert(decodeFidoPresence(p,f.out.data(),f.n,settingKeys) && p.presence.keys==FidoPolicy.keys);
	f.prepare(); f.grant(); assert(f.queue()==H::Ok && f.n==1 && f.out[0]==1 && f.coordinator.writeActive());
	assert(!f.http.advance() && !applied && !f.coordinator.beginFido());
	assert(!f.router.responseComplete(f.peer.connection+1,true,f.port.now));
	assert(f.complete() && !applied && f.coordinator.writeActive());
	assert(f.http.advance() && applied==1 && !f.coordinator.writeActive());
	assert(f.access.mode()==M::Restricted && !f.http.advance());
	f.login(); assert(f.request("/api/v1/fido-presence-read")==H::Ok && f.n==16 && f.complete());
	assert(decodeFidoPresence(p,f.out.data(),f.n,settingKeys) && p.presence.keys==1);
}
void testOwnerBinding(){
	Fixture f; f.login();
	ManagerOwnerSession other(f.access);
	auto login=other.beginLogin(f.peer.channel,f.peer.transport,f.port.now);
	assert(login && other.complete(f.peer.channel,login,true,f.port.now));
	ManagerHttpFidoPresence<Port> mixed(f.access,other,f.service,f.port);
	++f.peer.connection;
	const char* path="/api/v1/fido-presence-read";
	assert(mixed.dispatch({true,{path,std::strlen(path)},{}},f.peer,f.port.now,f.out.data(),f.out.size(),f.n)==H::Denied);
	assert(!f.n && !f.coordinator.writeActive());
}
void testDenied(){
	Fixture f;
	assert(f.request("/api/v1/fido-presence-read")==H::Denied); f.complete();
	assert(f.access.select(M::Basic,true)); f.peer.generation=f.access.generation(); f.peer.transport=T::Http;
	assert(f.request("/api/v1/fido-presence-read")==H::Denied); f.complete(); f.peer.transport=T::VerifiedHttps;
	assert(f.access.select(M::Secure,true)); f.peer.generation=f.access.generation(); assert(f.request("/api/v1/fido-presence-read")==H::Denied); f.complete();
	f.login(); f.port.trusted=false; assert(f.request("/api/v1/fido-presence-read")==H::Denied); f.complete(); f.port.trusted=true;
	assert(f.request("/api/v1/fido-presence-prepare",f.record.data(),15)==H::Invalid); f.complete();
	assert(f.request("/api/v1/fido-presence-prepare",f.record.data(),16,7)==H::Invalid); f.complete();
	f.prepare(); assert(f.queue()==H::Denied); f.complete(); assert(!applied && !f.coordinator.writeActive());
	f.prepare(); f.grant(); assert(f.request("/api/v1/fido-presence-commit",f.target.data(),8,0)==H::Invalid); f.complete(); assert(!applied && !f.coordinator.writeActive());
	assert(f.request("/api/v1/fido-presence-cancel",f.target.data(),8)==H::Ok && f.complete());
}
void testDelivery(){
	for(unsigned reason=0;reason<9;++reason){
		Fixture f; f.login(); f.prepare(); f.grant(); assert(f.queue()==H::Ok);
		if(reason==0){ assert(!f.complete(false)); }
		else if(reason==1){ f.port.now+=5000; assert(!f.complete()); }
		else if(reason==2){ f.port.trusted=false; assert(!f.router.permit(f.peer,f.port.now)); f.port.trusted=true; assert(!f.complete()); }
		else if(reason==3){ f.router.channelClosed(f.peer.channel,f.port.now); }
		else{
			assert(f.complete());
			if(reason==4){ f.port.quiet=false; }
			if(reason==5){ f.access.connectionChanged(); }
			if(reason==6){ f.port.now+=30000; }
			if(reason==7){ settingKeys=1; }
			if(reason==8){ f.router.channelClosed(f.peer.channel,f.port.now); }
		}
		assert(!f.http.advance() && !applied && !f.coordinator.writeActive());
		assert(f.settings.policy().presence.keys==FidoPolicy.keys);
		const auto id=f.coordinator.beginFido(); assert(id && f.coordinator.finishFido(id));
	}
	Fixture f; f.login(); assert(f.request("/api/v1/fido-presence-prepare",f.record.data(),16)==H::Ok && !f.complete(false)); f.prepare();
	assert(f.request("/api/v1/fido-presence-auth-begin",f.target.data(),8)==H::Ok); auto auth=static_cast<std::uint32_t>(f.number(4)); assert(!f.complete(false) && !f.owner.complete(1,auth,true,f.port.now)); f.prepare();
}
void testConfigConflict(){
	Fixture f; f.login();
	const ConfigApprovalPolicy policy{{ConfigGestureKind::ChordHold,3,3000,150}};
	ConfigApprovalSettings settings(f.access,policy,ConfigAllowedKeys,[](const ConfigApprovalPolicy&){ return true; });
	ManagerConfigApproval config(settings,f.coordinator);
	const auto id=config.prepare(1,T::VerifiedHttps,policy,f.port.now); assert(id);
	const auto attempt=config.beginReauth(1,id,T::VerifiedHttps,f.port.now); assert(attempt);
	const auto ticket=f.coordinator.beginAuthentication(1,T::VerifiedHttps,attempt,f.port.now); assert(ticket);
	// 設定承認側も再認証中の確定失敗で共有予約を残さない。
	assert(!config.commit(1,id,T::VerifiedHttps,f.port.now,true,true));
	assert(!f.coordinator.canContinue(ticket,f.port.now));
	assert(!f.owner.complete(1,attempt,true,f.port.now) && f.coordinator.finishAuthentication(ticket,false));
	f.prepare(); f.grant(); assert(f.queue()==H::Ok && f.complete());
	assert(!config.prepare(1,T::VerifiedHttps,policy,f.port.now));
	assert(f.http.advance() && applied==1);
}
}
int main(){ testNormal(); testOwnerBinding(); testDenied(); testDelivery(); testConfigConflict(); }
