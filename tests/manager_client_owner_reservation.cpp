#include "manager_client_owner_reservation.hpp"
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using R=ManagerClientRegistry<2>; using W=OwnerLogWrite; using S=OwnerLogState; using K=ManagerWriteKind; using M=ManagerMode; using T=ManagerTransport;
struct Log {
	using Payload=R::Image;
	Payload image=R::initial(); void (*committed)(void*)=nullptr; void* context=nullptr;
	S load(Payload& out){ out=image; return S::Ready; }
	template<class Guard> W append(const Payload* before,const Payload& next,Guard guard){ if(!before || *before!=image){ return W::Conflict; } if(!guard()){ return W::Denied; } image=next; if(committed){ committed(context); } return W::Saved; }
};
void testReservation(){
	ManagerAccess access({true,true,true}); ManagerOwnerSession owner(access); ManagerWriteCoordinator coordinator(access,owner); ManagerClientOwnerReservation reservation(access,owner,coordinator);
	Log log; ManagerClientRegistryStore<2,Log> store(log); std::uint32_t now=10; std::uint64_t leaseId=4; bool connected=true;
	auto clock=[&](){ return now; }; auto live=[&](std::uint64_t channel){ return connected && channel==1; }; auto lease=[&](std::uint64_t channel,std::uint32_t){ if(channel==1){ return leaseId; } return std::uint64_t(0); };
	ManagerHttpPeer peer{1,access.generation(),T::VerifiedHttps,true,1}; ManagerClientOwnerRequest request; request.fingerprint[0]=1; request.record=7;
	auto prepare=[&](){ return reservation.prepare(peer,request,now,live,lease); }; auto execute=[&](std::uint64_t id){ return reservation.execute(peer,id,store,clock,live,lease); };
	auto reauth=[&](std::uint64_t id){ const auto a=reservation.beginReauth(peer,id,now,live,lease); CHECK(a); const auto ticket=coordinator.beginAuthentication(peer.channel,peer.transport,a,now); CHECK(ticket && owner.complete(peer.channel,a,true,now) && coordinator.finishAuthentication(ticket,true)); };
	CHECK(!prepare()); CHECK(access.select(M::Secure,true)); peer.generation=access.generation(); CHECK(!prepare());
	const auto login=owner.beginLogin(1,T::VerifiedHttps,now); CHECK(login && owner.complete(1,login,true,now));
	peer.transport=T::Http; CHECK(!prepare()); peer.transport=T::VerifiedHttps;
	auto id=prepare(); CHECK(id && execute(id)==W::Denied); CHECK(!coordinator.writeActive());
	id=prepare(); CHECK(id); reauth(id); CHECK(execute(id)==W::Saved); ManagerClientScope scope; CHECK(R::find(log.image,request.fingerprint,scope) && scope.record==7);
	CHECK(execute(id)==W::Denied); request.kind=K::RevokeClient; request.client=scope.client; request.record=0; request.fingerprint={};
	id=prepare(); CHECK(id); reauth(id); leaseId=5; CHECK(execute(id)==W::Denied);
	id=prepare(); CHECK(id); reauth(id); const auto fido=coordinator.beginFido(); CHECK(fido && coordinator.finishFido(fido)); CHECK(execute(id)==W::Denied);
	id=prepare(); CHECK(id); reauth(id); CHECK(execute(id)==W::Saved); CHECK(!R::find(log.image,ManagerClientFingerprint{{1}},scope));
	request={}; request.fingerprint[0]=2; request.record=8; id=prepare(); CHECK(id); reauth(id);
	log.context=&connected; log.committed=[](void* p){ *static_cast<bool*>(p)=false; };
	CHECK(execute(id)==W::Uncertain && !coordinator.writeActive()); CHECK(R::find(log.image,request.fingerprint,scope));
}
int main(){ testReservation(); std::cout<<"manager client owner reservation PASS\n"; }
