#include <keycore/manager_cm_session.hpp>
#include <cassert>
using namespace keycore;
struct Provider {
	std::uint64_t value=0,serial=0;
	unsigned invalidations=0;
	void invalidate(){ value=0; ++invalidations; }
	std::uint64_t grant() const{ return value; }
	bool authenticate(const std::uint8_t* pin,std::size_t size){ if(!pin || size!=4){ return false; } value=++serial; return true; }
};
int main(){
	ManagerAccess access({true,true,false}); ManagerOwnerSession owner(access); ManagerWriteCoordinator coordinator(access,owner);
	Provider provider; ManagerCmSession<Provider> cm(access,owner,coordinator,provider);
	std::uint32_t now=1; auto clock=[&](){ return now; }; const std::uint8_t pin[4]={'1','2','3','4'};
	assert(access.select(ManagerMode::Secure,true)); ManagerHttpPeer peer{1,access.generation(),ManagerTransport::VerifiedHttps,true};
	const auto auth=owner.beginLogin(peer.channel,peer.transport,now); assert(auth && owner.complete(peer.channel,auth,true,now));
	const auto session=owner.sessionId(peer.channel,now); auto get=[&](){ return cm.authenticate(peer,pin,sizeof(pin),clock); };
	assert(get()); const auto first=cm.lease(peer,session,now),grant=provider.grant(); assert(first && grant && cm.stillAuthorized(session,grant,now));
	const auto ticket=coordinator.beginFido(); assert(ticket);
	// Providerの借用中に失効を検査しても、破壊的消去は行わない。
	const auto before=provider.invalidations; assert(!cm.stillAuthorized(session,grant,now) && provider.invalidations==before);
	assert(!cm.lease(peer,session,now) && !provider.grant() && provider.invalidations==before+1);
	assert(!get() && coordinator.finishFido(ticket));
	assert(!cm.grantFor(session,now) && get()); const auto second=cm.lease(peer,session,now); assert(second && second!=first);
	const auto ticket2=coordinator.beginFido(); assert(ticket2 && coordinator.finishFido(ticket2));
	assert(!cm.grantFor(session,now) && !provider.grant());
	assert(get()); owner.lock(); cm.poll(now); assert(!provider.grant() && !cm.lease(peer,session,now));
}
