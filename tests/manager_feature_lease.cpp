#include <manager_secret_lifecycle.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
void testFeatureLease(){
	ManagerAccess access({true,true,false}); ManagerOwnerSession owner(access); ManagerSecretLifecycle lifecycle(access,owner);
	std::uint32_t t=100; bool allowed=true; unsigned uses=0;
	const auto now=[&](){ return t; }; const auto permit=[&](){ return allowed; };
	const auto load=[](SecretBuffer<32>& key){ std::fill_n(key.data(),key.size(),0x5a); return true; };
	const auto use=[&](const SecretBuffer<32>& key,auto guard){ CHECK(guard() && key.data()[0]==0x5a); ++uses; return true; };
	const auto login=[&](){ const auto id=owner.beginLogin(1,ManagerTransport::VerifiedHttps,t); CHECK(id && owner.complete(1,id,true,t)); };
	CHECK(!lifecycle.featureLease(t)); CHECK(access.select(ManagerMode::Secure,true)); login(); CHECK(lifecycle.configureFeature(true,false,{10,30}));
	CHECK(!lifecycle.withFeatureKeyGuarded(0,now,permit,use)); CHECK(lifecycle.unlockFeature(1,now,permit,load)); const auto first=lifecycle.featureLease(t); CHECK(first);
	CHECK(lifecycle.withFeatureKeyGuarded(first,now,permit,use) && uses==1);
	lifecycle.lockFeature(); CHECK(!lifecycle.featureLease(t)); CHECK(lifecycle.unlockFeature(1,now,permit,load)); const auto second=lifecycle.featureLease(t); CHECK(second>first);
	CHECK(!lifecycle.withFeatureKeyGuarded(first,now,permit,use) && uses==1 && lifecycle.featureLease(t)==second);
	CHECK(lifecycle.withFeatureKeyGuarded(second,now,permit,use) && uses==2);
	t+=9; CHECK(lifecycle.featureLease(t)==second); ++t; CHECK(!lifecycle.featureLease(t)); CHECK(!lifecycle.withFeatureKeyGuarded(second,now,permit,use) && uses==2);
	CHECK(lifecycle.unlockFeature(1,now,permit,load)); const auto third=lifecycle.featureLease(t); CHECK(third>second);
	CHECK(!lifecycle.withFeatureKeyGuarded(third,now,permit,[&](const SecretBuffer<32>&,auto guard){ CHECK(guard()); allowed=false; CHECK(!guard()); allowed=true; CHECK(!guard()); return false; })); CHECK(!lifecycle.featureLease(t));
	CHECK(lifecycle.unlockFeature(1,now,permit,load)); const auto fourth=lifecycle.featureLease(t); CHECK(fourth>third);
	lifecycle.channelClosed(1); CHECK(lifecycle.featureLease(t)==fourth); login(); CHECK(lifecycle.configureFeature(true,true,{10,30})); CHECK(!lifecycle.featureLease(t));
	CHECK(lifecycle.unlockFeature(1,now,permit,load)); const auto fifth=lifecycle.featureLease(t); CHECK(fifth>fourth);
	lifecycle.channelClosed(1); CHECK(!lifecycle.featureLease(t)); login(); CHECK(lifecycle.unlockFeature(1,now,permit,load)); CHECK(lifecycle.featureLease(t)>fifth);
	lifecycle.connectionChanged(); CHECK(!lifecycle.featureLease(t)); CHECK(access.select(ManagerMode::Secure,true)); login(); CHECK(lifecycle.unlockFeature(1,now,permit,load));
	CHECK(lifecycle.featureLease(t)>fifth); CHECK(access.select(ManagerMode::Basic,true)); CHECK(!lifecycle.featureLease(t));
}
int main(){ testFeatureLease(); std::cout<<"manager feature lease PASS\n"; }
