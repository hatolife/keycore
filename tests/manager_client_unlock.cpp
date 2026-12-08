#include "../keycore/auth/transport/manager_client_unlock.hpp"
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using R=ManagerClientRegistry<2>; using K=ManagerClientResource;
void testUnlock(){
	ManagerAccess access({true,true,true}); ManagerClientUnlock<2> unlock(access); ManagerClientFingerprint a{}; a[0]=1;
	auto image=R::initial(); R::Image next{}; CHECK(R::add(image,a,K::Password,7,next)); image=next;
	ManagerClientPeer peer{a,1,access.generation(),ManagerTransport::PairedEncrypted}; std::uint32_t t=100; bool linked=true,approved=false,permitted=true; unsigned loads=0;
	auto now=[&](){ return t; }; auto live=[&](const ManagerClientPeer& p){ return linked && p.fingerprint==a; }; auto load=[&](R::Image& out){ out=image; return true; };
	auto approve=[&](const ManagerClientPeer&,const ManagerClientScope& scope){ return approved && scope.record==7 && scope.resource==K::Password; };
	auto key=[&](const ManagerClientScope&,SecretBuffer<32>& k){ ++loads; std::fill_n(k.data(),k.size(),0xa5); return true; };
	auto open=[&](){ return unlock.unlock(peer,K::Password,7,{10,30},now,live,load,approve,key); };
	auto lease=[&](){ return unlock.lease(peer,K::Password,7,t,live,load); };
	auto permit=[&](){ return permitted; }; auto use=[&](std::uint64_t id){ return unlock.use(peer,K::Password,7,id,now,live,load,permit,[](const SecretBuffer<32>& k,auto guard){ return guard() && k.data()[0]==0xa5; }); };
	CHECK(!open()); CHECK(access.select(ManagerMode::Paired,true)); peer.generation=access.generation(); CHECK(!open() && loads==0);
	approved=true; CHECK(!unlock.unlock(peer,K::OtpCode,7,{10,30},now,live,load,approve,key)); CHECK(!unlock.unlock(peer,K::Password,7,{10,300001},now,live,load,approve,key));
	CHECK(open()); const auto first=lease(); CHECK(first && use(first)); CHECK(!unlock.lease(peer,K::Password,8,t,live,load)); auto wrong=peer; ++wrong.channel; CHECK(!unlock.lease(wrong,K::Password,7,t,live,load));
	t+=9; CHECK(lease()==first); ++t; CHECK(!lease() && !use(first)); CHECK(open()); auto second=lease(); CHECK(second && second!=first && !use(first));
	CHECK(unlock.use(peer,K::Password,7,second,now,live,load,permit,[&](const SecretBuffer<32>&,auto guard){ CHECK(guard()); permitted=false; CHECK(!guard()); return true; })==false); CHECK(!lease());
	permitted=true; CHECK(open()); CHECK(R::revoke(image,1,next)); image=next; CHECK(!lease()); CHECK(!open());
	CHECK(R::add(image,a,K::Password,7,next)); image=next; CHECK(open()); unlock.channelClosed(1); CHECK(!lease());
	CHECK(open()); linked=false; CHECK(!lease()); linked=true; CHECK(open()); access.stop(); CHECK(!lease());
}
int main(){ testUnlock(); std::cout<<"manager client unlock PASS\n"; }
