#include <manager_secret_lifecycle.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
void testLifecycle(){
	ManagerAccess access({true,true,false}); ManagerOwnerSession session(access); ManagerSecretLifecycle lifecycle(access,session);
	std::uint32_t t=0; bool allowed=true; const std::uint8_t* manager=nullptr; const std::uint8_t* feature=nullptr;
	auto now=[&](){ return t; }; auto permit=[&](){ return allowed; };
	auto loadManager=[](SecretBuffer<32>& key){ std::fill_n(key.data(),key.size(),0x5a); return true; };
	auto loadFeature=[](SecretBuffer<32>& key){ std::fill_n(key.data(),key.size(),0xa5); return true; };
	auto useManager=[&](const SecretBuffer<32>& key){ manager=key.data(); CHECK(manager[0]==0x5a); return true; };
	auto useFeature=[&](const SecretBuffer<32>& key){ feature=key.data(); CHECK(feature[0]==0xa5); return true; };
	auto cleared=[](const std::uint8_t* p){ CHECK(p); for(std::size_t i=0;i<32;++i){ CHECK(p[i]==0); } };
	auto login=[&](){ auto id=session.beginLogin(1,ManagerTransport::VerifiedHttps,t); CHECK(id && session.complete(1,id,true,t)); };
	CHECK(!lifecycle.unlockManager(1,now,permit,loadManager)); CHECK(access.select(ManagerMode::Secure,true)); login();
	CHECK(!lifecycle.unlockFeature(1,now,permit,loadFeature));
	CHECK(lifecycle.configureFeature(true,false,{900000,1800000}));
	CHECK(lifecycle.unlockManager(1,now,permit,loadManager)); CHECK(lifecycle.unlockFeature(1,now,permit,loadFeature));
	CHECK(!lifecycle.withManagerKey(2,now,permit,useManager)); CHECK(lifecycle.withManagerKey(1,now,permit,useManager)); CHECK(lifecycle.withFeatureKey(now,permit,useFeature));
	login(); lifecycle.poll(t); cleared(manager); CHECK(lifecycle.withFeatureKey(now,permit,useFeature));
	CHECK(lifecycle.unlockManager(1,now,permit,loadManager)); CHECK(lifecycle.withManagerKey(1,now,permit,useManager));
	t=300000; lifecycle.poll(t); cleared(manager); CHECK(!session.authenticated(1,t)); CHECK(lifecycle.withFeatureKey(now,permit,useFeature));
	lifecycle.channelClosed(1); CHECK(lifecycle.withFeatureKey(now,permit,useFeature)); lifecycle.connectionChanged(); cleared(feature); CHECK(!lifecycle.withFeatureKey(now,permit,useFeature));
	CHECK(access.select(ManagerMode::Secure,true)); login(); CHECK(lifecycle.configureFeature(true,true,{900000,1800000}));
	CHECK(lifecycle.unlockFeature(1,now,permit,loadFeature)); CHECK(lifecycle.withFeatureKey(now,permit,useFeature)); lifecycle.channelClosed(1); cleared(feature);
	login(); CHECK(lifecycle.unlockFeature(1,now,permit,loadFeature)); CHECK(lifecycle.withFeatureKey(now,permit,useFeature)); CHECK(access.select(ManagerMode::Basic,true)); lifecycle.poll(t); cleared(feature);
	CHECK(access.select(ManagerMode::Secure,true)); login(); CHECK(lifecycle.unlockFeature(1,now,permit,loadFeature)); CHECK(lifecycle.withFeatureKey(now,permit,useFeature)); allowed=false; CHECK(!lifecycle.withFeatureKey(now,permit,useFeature)); cleared(feature);
	allowed=true; CHECK(lifecycle.unlockManager(1,now,permit,loadManager)); CHECK(lifecycle.withManagerKey(1,now,permit,useManager)); CHECK(lifecycle.unlockFeature(1,now,permit,loadFeature)); CHECK(lifecycle.withFeatureKey(now,permit,useFeature)); lifecycle.lockAll(); cleared(manager); cleared(feature); CHECK(!session.authenticated(1,t));
}
void testConfiguredLimits(){
	ManagerAccess access({true,true,false}); ManagerOwnerSession session(access); ManagerSecretLifecycle lifecycle(access,session);
	std::uint32_t t=0; bool allowed=true; const std::uint8_t* retained=nullptr;
	auto now=[&](){ return t; }; auto permit=[&](){ return allowed; };
	auto load=[](SecretBuffer<32>& key){ std::fill_n(key.data(),key.size(),0xa5); return true; };
	auto use=[&](const SecretBuffer<32>& key){ retained=key.data(); CHECK(retained[0]==0xa5); return true; };
	auto cleared=[&](){ CHECK(retained); for(std::size_t i=0;i<32;++i){ CHECK(retained[i]==0); } };
	auto login=[&](){ const auto id=session.beginLogin(1,ManagerTransport::VerifiedHttps,t); CHECK(id && session.complete(1,id,true,t)); };
	CHECK(access.select(ManagerMode::Secure,true)); login();
	CHECK(lifecycle.unlockManager(1,now,permit,load)); CHECK(lifecycle.withManagerKey(1,now,permit,use));
	CHECK(lifecycle.configureManager({10,30})); cleared(); CHECK(!session.authenticated(1,t)); login();
	CHECK(lifecycle.unlockManager(1,now,permit,load)); CHECK(lifecycle.withManagerKey(1,now,permit,use));
	t=9; lifecycle.poll(t); CHECK(session.authenticated(1,t) && retained[0]==0xa5);
	t=10; lifecycle.poll(t); CHECK(!session.authenticated(1,t)); cleared();
	login(); CHECK(lifecycle.unlockManager(1,now,permit,load)); CHECK(lifecycle.withManagerKey(1,now,permit,use));
	CHECK(!lifecycle.configureManager({10,1800001})); cleared(); CHECK(!session.authenticated(1,t)); login();
	CHECK(lifecycle.unlockManager(1,now,permit,load)); CHECK(lifecycle.withManagerKey(1,now,permit,use));
	t=19; CHECK(session.admit(1,ManagerOperation::ReadPasskeys,0,false,t)); CHECK(lifecycle.withManagerKey(1,now,permit,use));
	t=28; CHECK(session.admit(1,ManagerOperation::ReadPasskeys,0,false,t)); CHECK(lifecycle.withManagerKey(1,now,permit,use));
	t=37; CHECK(session.admit(1,ManagerOperation::ReadPasskeys,0,false,t)); CHECK(lifecycle.withManagerKey(1,now,permit,use));
	t=40; lifecycle.poll(t); CHECK(!session.authenticated(1,t)); cleared();
	login(); CHECK(lifecycle.configureFeature(true,false,{10,30})); CHECK(lifecycle.unlockFeature(1,now,permit,load));
	CHECK(lifecycle.withFeatureKeyGuarded(now,permit,[&](const SecretBuffer<32>& key,auto guard){ CHECK(guard()); CHECK(use(key)); return guard(); }));
	CHECK(!lifecycle.withFeatureKeyGuarded(now,permit,[&](const SecretBuffer<32>& key,auto guard){ CHECK(use(key)); t+=10; CHECK(!guard()); CHECK(!guard()); return false; })); cleared();
	login(); CHECK(lifecycle.unlockFeature(1,now,permit,load)); CHECK(lifecycle.withFeatureKey(now,permit,use));
	CHECK(!lifecycle.withFeatureKeyGuarded(now,permit,[&](const SecretBuffer<32>&,auto guard){ allowed=false; CHECK(!guard()); allowed=true; CHECK(!guard()); return false; })); cleared();
}
int main(){ testLifecycle(); testConfiguredLimits(); std::cout<<"manager secret lifecycle tests PASS\n"; }
