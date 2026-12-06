#include <manager_http_configuration.hpp>
#include <manager_http_keymap.hpp>
#include <keycore/manager_http_slot.hpp>
#include <keycore/manager_http_router.hpp>
#include <cstdlib>
#include <iostream>
#include <string>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using S=ManagerHttpStatus; using M=ManagerMode; using T=ManagerTransport; using A=ManagerSettingApproval;
// 実製品と同寸法の画像を使い、権限・通信・予約境界を独立検証する。
struct Runtime {
	using Image=std::array<std::uint8_t,1952>;
	using Legacy=std::array<std::uint8_t,896>;
	Image current{};
	unsigned applies=0;
	Runtime(){ current[0]=1; }
	bool capture(Legacy&,Image& out) const{ out=current; return true; }
	bool valid(const Image& in) const{ return in[0]==1 && in.back()==0; }
	bool matchesCaptured(const Image& in) const{ return in==current; }
	bool apply(const Image& in,std::uint32_t,bool allowed,bool idle){ CHECK(allowed && idle); current=in; ++applies; return true; }
};
struct Fixture {
	ManagerAccess access;
	ManagerOwnerSession owner{access}; ManagerWriteCoordinator coordinator{access,owner};
	Runtime runtime; Runtime::Legacy scratch{};
	ManagerHttpConfiguration<Runtime> api{runtime,scratch,7,access,coordinator};
	ManagerHttpSlot<> slot;
	ManagerHttpPeer peer{1,access.generation(),T::Http,true};
	Runtime::Image candidate=runtime.current,output{};
	std::uint32_t now=10;
	std::size_t written=0;
	explicit Fixture(ManagerSettingPolicy policy={}):access({true,true,false},policy){ candidate[16]=4; candidate[912]=5; }
	void select(M mode){ CHECK(access.select(mode,true)); peer.generation=access.generation(); if(mode==M::Secure){ peer.transport=T::VerifiedHttps; } }
	void login(){ const auto auth=owner.beginLogin(peer.channel,peer.transport,now); CHECK(auth && owner.complete(peer.channel,auth,true,now)); }
	std::string body() const{ return {reinterpret_cast<const char*>(candidate.data()),candidate.size()}; }
	S call(const std::string& path,const std::string& data,bool idle=true,std::size_t capacity=1952){
		const char* origin="http://keycore.local"; if(peer.transport==T::VerifiedHttps){ origin="https://keycore.local"; }
		const ManagerHttpPolicy policy{"keycore.local",origin,"0123456789abcdef0123456789abcdef",4096};
		const auto req="POST /api/v1/"+path+" HTTP/1.1\r\nHost: keycore.local\r\nOrigin: "+origin+"\r\nContent-Length: "+std::to_string(data.size())+"\r\nContent-Type: application/octet-stream\r\nX-KeyCore-CSRF: 0123456789abcdef0123456789abcdef\r\n\r\n"+data;
		CHECK(slot.begin(peer.channel,peer.generation,now,policy));
		CHECK(slot.append(peer.channel,peer.generation,now,req.data(),req.size())==ManagerHttpResult::Ok);
		ManagerHttpRequest decoded; CHECK(slot.take(peer.channel,peer.generation,now,decoded));
		const auto result=api.dispatch(decoded,peer,now,idle,output.data(),capacity,written); CHECK(slot.finish(peer.channel));
		if(result!=S::Ok){ CHECK(!written); } return result;
	}
	std::string reserve(){ CHECK(call("configuration-prepare",body(),false)==S::Ok && written==8); return {reinterpret_cast<const char*>(output.data()),8}; }
	void reauth(const std::string& id){ CHECK(call("configuration-auth-begin",id)==S::Ok && written==4); const auto auth=imageRead32(output.data()); CHECK(auth && owner.complete(peer.channel,auth,true,now)); }
};
void testBasic(){
	Fixture f; CHECK(f.call("configuration","")==S::Denied); f.select(M::Basic);
	CHECK(f.call("configuration","",true,1951)==S::Invalid);
	CHECK(f.call("configuration","")==S::Ok && f.written==1952 && f.output==f.runtime.current);
	CHECK(f.call("configuration-prepare",f.body(),true,7)==S::Invalid);
	f.candidate.back()=1; CHECK(f.call("configuration-prepare",f.body())==S::Invalid); f.candidate.back()=0;
	CHECK(f.call("configuration-prepare",f.body().substr(1))==S::Invalid);
	auto id=f.reserve(); CHECK(f.call("configuration","")==S::Busy);
	CHECK(f.call("configuration-commit",id)==S::Denied && !f.runtime.applies);
	id=f.reserve(); CHECK(f.coordinator.physical(1,f.now)); const auto expected=f.candidate; f.candidate[912]=8;
	CHECK(f.call("configuration-commit",id)==S::Ok && f.runtime.current==expected && f.runtime.applies==1);
	CHECK(f.call("configuration-commit",id)==S::Denied);
	CHECK(f.call("configuration","")==S::Ok && f.output==expected);
	CHECK(f.call("save","")==S::NotFound);
}
void testSecure(){
	Fixture f({true,A::Both,A::Physical}); f.select(M::Basic);
	CHECK(f.call("configuration-prepare",f.body())==S::Denied);
	f.select(M::Secure); CHECK(f.call("configuration-prepare",f.body())==S::Denied); f.login();
	auto id=f.reserve(); CHECK(f.coordinator.physical(1,f.now)); CHECK(f.call("configuration-commit",id)==S::Denied);
	id=f.reserve(); f.reauth(id); CHECK(f.call("configuration-commit",id)==S::Denied);
	id=f.reserve(); CHECK(f.coordinator.physical(2,f.now)); f.reauth(id);
	f.peer.channel=2; CHECK(f.call("configuration-commit",id)==S::Denied); f.peer.channel=1;
	CHECK(f.call("configuration-commit",id)==S::Ok && f.runtime.current==f.candidate && f.runtime.applies==1);
}
void testInvalidation(){
	for(unsigned kind=0;kind<7;++kind){
		Fixture f; f.select(M::Basic); auto id=f.reserve(); CHECK(f.coordinator.physical(1,f.now)); const auto before=f.runtime.current;
		if(kind==0){ CHECK(f.call("configuration-cancel",id)==S::Ok); }
		if(kind==1){ f.api.channelClosed(1); }
		if(kind==2){ f.now+=30000; }
		if(kind==3){ const auto ticket=f.coordinator.beginFido(); CHECK(ticket && f.coordinator.finishFido(ticket)); }
		if(kind==4){ CHECK(f.call("configuration-commit",id,false)==S::Busy); }
		if(kind==5){ id[0]^=1; CHECK(f.call("configuration-commit",id)==S::Denied); id[0]^=1; }
		if(kind==6){ f.select(M::Basic); }
		CHECK(f.call("configuration-commit",id)==S::Denied && f.runtime.current==before && !f.runtime.applies);
	}
	for(auto offset:{16u,912u}){
		Fixture f; f.select(M::Basic); auto id=f.reserve(); CHECK(f.coordinator.physical(1,f.now)); f.runtime.current[offset]=9;
		const auto changed=f.runtime.current; CHECK(f.call("configuration-commit",id)==S::Conflict && f.runtime.current==changed && !f.runtime.applies);
	}
}
void testSharedFence(){
	Fixture f; f.select(M::Basic);
	Action live[1]{key(4)}; DynamicKeymap map(live,1,1);
	ManagerHttpKeymap<1> keys(map,7,f.access,f.coordinator);
	std::array<std::uint8_t,20> k{},out{}; CHECK(saveKeymap(map,7,k.data(),k.size()));
	ManagerHttpRequest req{true,{"/api/v1/apply-prepare",21},{reinterpret_cast<const char*>(k.data()),k.size()}}; std::size_t n=0;
	auto id=f.reserve(); CHECK(keys.handle(req,f.peer,f.now,true,out.data(),out.size(),n)==ManagerKeymapResult::Denied);
	CHECK(f.call("configuration-cancel",id)==S::Ok);
	CHECK(keys.handle(req,f.peer,f.now,true,out.data(),out.size(),n)==ManagerKeymapResult::Ok && n==8);
	CHECK(f.call("configuration-prepare",f.body())==S::Denied);
	keys.channelClosed(f.peer.channel); id=f.reserve(); CHECK(f.call("configuration-cancel",id)==S::Ok);
}
void testDeliveryCancellation(){
	Fixture f; f.select(M::Basic); f.peer.connection=11;
	auto id=f.reserve(); CHECK(f.coordinator.physical(1,f.now));
	f.api.responseComplete(10,false,f.now);
	f.api.responseComplete(11,false,f.now);
	CHECK(f.call("configuration-commit",id)==S::Denied && !f.runtime.applies);
	f.peer.connection=12; id=f.reserve();
	f.api.responseComplete(11,false,f.now);
	f.api.responseComplete(12,true,f.now);
	f.api.responseComplete(12,false,f.now);
	CHECK(f.coordinator.physical(2,f.now));
	CHECK(f.call("configuration-commit",id)==S::Ok && f.runtime.applies==1);
	Fixture g({true,A::Both,A::Physical}); g.select(M::Secure); g.login();
	g.peer.connection=21; id=g.reserve(); g.api.responseComplete(21,true,g.now);
	g.peer.connection=22; CHECK(g.call("configuration-auth-begin",id)==S::Ok && g.written==4);
	const auto auth=imageRead32(g.output.data());
	g.api.responseComplete(22,false,g.now);
	CHECK(!g.owner.complete(g.peer.channel,auth,true,g.now));
	CHECK(g.call("configuration-commit",id)==S::Denied && !g.runtime.applies);
	g.peer.connection=23; id=g.reserve(); g.api.responseComplete(23,true,g.now);
	g.peer.connection=24; g.reauth(id);
	g.api.responseComplete(22,false,g.now);
	g.api.responseComplete(24,true,g.now);
	CHECK(g.coordinator.physical(1,g.now));
	CHECK(g.call("configuration-commit",id)==S::Ok && g.runtime.applies==1);
}
void testRouterDelivery(){
	Fixture f; f.select(M::Basic); using Api=ManagerHttpConfiguration<Runtime>;
	const ManagerHttpRoute routes[]={{&f.api,Api::matches,
		[](void* ctx,const ManagerHttpRequest& req,const ManagerHttpPeer& peer,std::uint32_t now,std::uint8_t* out,std::size_t cap,std::size_t& written){ return static_cast<Api*>(ctx)->dispatch(req,peer,now,true,out,cap,written); },
		[](void* ctx,const ManagerHttpPeer& peer,std::uint32_t now){ return static_cast<Api*>(ctx)->permit(peer,now); },
		[](void* ctx,std::uint64_t connection,bool delivered,std::uint32_t now){ static_cast<Api*>(ctx)->responseComplete(connection,delivered,now); },
		[](void* ctx,std::uint64_t channel){ static_cast<Api*>(ctx)->channelClosed(channel); }}};
	ManagerHttpRouter<1> router(f.access,routes);
	const auto body=f.body();
	const ManagerHttpRequest req{true,{"/api/v1/configuration-prepare",29},{body.data(),body.size()}};
	auto prepare=[&](){ ++f.peer.connection; CHECK(router.dispatch(req,f.peer,f.now,f.output.data(),f.output.size(),f.written)==S::Ok && f.written==8); return std::string(reinterpret_cast<const char*>(f.output.data()),8); };
	auto id=prepare(); CHECK(router.permit(f.peer,f.now));
	CHECK(!router.responseComplete(f.peer.connection,false,f.now));
	CHECK(f.call("configuration-commit",id)==S::Denied && !f.runtime.applies);
	id=prepare(); CHECK(router.permit(f.peer,f.now));
	f.now+=30000; f.api.poll(f.now);
	CHECK(!router.permit(f.peer,f.now) && !router.responseComplete(f.peer.connection,true,f.now));
	id=prepare(); CHECK(!router.responseComplete(f.peer.connection-1,false,f.now));
	CHECK(router.responseComplete(f.peer.connection,true,f.now));
	CHECK(f.coordinator.physical(1,f.now));
	CHECK(f.call("configuration-commit",id)==S::Ok && f.runtime.applies==1);
}
void testCompareEdit(){
	Fixture f; f.select(M::Basic);
	const std::string baseline(reinterpret_cast<const char*>(f.runtime.current.data()),f.runtime.current.size());
	const auto body=baseline+f.body();
	CHECK(f.call("configuration-prepare-edit",body.substr(1))==S::Invalid);
	f.runtime.current[16]=9;
	CHECK(f.call("configuration-prepare-edit",body)==S::Conflict && !f.runtime.applies);
	f.runtime.current[16]=0;
	CHECK(f.call("configuration-prepare-edit",body,false)==S::Ok && f.written==8);
	std::string id(reinterpret_cast<const char*>(f.output.data()),8);
	CHECK(f.call("configuration-commit",id)==S::Denied && !f.runtime.applies);
	CHECK(f.call("configuration-prepare-edit",body,false)==S::Ok && f.written==8);
	id.assign(reinterpret_cast<const char*>(f.output.data()),8);
	CHECK(f.coordinator.physical(1,f.now));
	CHECK(f.call("configuration-commit",id)==S::Ok && f.runtime.current==f.candidate && f.runtime.applies==1);
	CHECK(f.call("configuration-commit",id)==S::Denied);
}
int main(){ testCompareEdit(); testBasic(); testSecure(); testInvalidation(); testSharedFence(); testDeliveryCancellation(); testRouterDelivery(); std::cout<<"manager HTTP configuration tests PASS\n"; }
