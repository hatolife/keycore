#include "manager_fido_presence.hpp"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
using namespace keycore;
using namespace ss44;
namespace {
std::uint32_t settingKeys=ConfigApprovalKeys;
unsigned applied=0;
bool applyOk=true;
FidoPresenceConfig last{};
bool accepts(const FidoPresenceConfig& p){ return p.valid(settingKeys); }
bool apply(const FidoPresenceConfig& p){ if(!applyOk){ return false; } ++applied; last=p; return true; }
struct Fixture {
	ManagerAccess access{{true,true,true}};
	ManagerOwnerSession owner{access};
	ManagerWriteCoordinator coordinator{access,owner};
	FidoPresenceSettings settings{access,apply,accepts};
	ManagerFidoPresence manager{settings,coordinator};
	FidoPresenceRecord record{};
	std::uint32_t now=10;
	static constexpr std::uint64_t Channel=1;
	static constexpr auto Https=ManagerTransport::VerifiedHttps;
	Fixture(){ settingKeys=ConfigApprovalKeys; applied=0; applyOk=true; last={}; assert(encodeFidoPresence(record,{{PresenceMode::Key,1,0},FidoInputPolicy::Forward,FidoNoticeStyle::None},settingKeys)); }
	void login(){ assert(access.select(ManagerMode::Secure,true)); const auto attempt=owner.beginLogin(Channel,Https,now); assert(attempt && owner.complete(Channel,attempt,true,now)); }
	std::uint64_t prepare(){ return manager.prepareRecord(Channel,Https,record.data(),record.size(),now); }
	std::uint64_t start(){ const auto target=prepare(); assert(target); return target; }
	std::uint32_t reauth(std::uint64_t target){ const auto attempt=manager.beginReauth(Channel,target,Https,now); assert(attempt); return attempt; }
	void grant(std::uint64_t target){ const auto attempt=reauth(target); const auto ticket=coordinator.beginAuthentication(Channel,Https,attempt,now); assert(ticket && coordinator.canContinue(ticket,now)); assert(owner.complete(Channel,attempt,true,now) && coordinator.finishAuthentication(ticket,true)); }
	bool commit(std::uint64_t target,bool confirmed=true,bool idle=true){ return manager.commit(Channel,target,Https,now,confirmed,idle); }
};
void testAccess(){
	Fixture f;
	assert(!f.prepare());
	assert(f.access.select(ManagerMode::Basic,true)); assert(!f.prepare());
	assert(!f.manager.prepareRecord(1,ManagerTransport::Http,f.record.data(),f.record.size(),f.now));
	assert(f.access.select(ManagerMode::Paired,true)); assert(!f.prepare());
	assert(f.access.select(ManagerMode::Secure,true)); assert(!f.prepare());
	f.login();
	assert(!f.manager.prepareRecord(2,Fixture::Https,f.record.data(),f.record.size(),f.now));
	assert(!f.manager.prepareRecord(1,ManagerTransport::ConfigHid,f.record.data(),f.record.size(),f.now));
	assert(!f.manager.prepareRecord(1,Fixture::Https,nullptr,f.record.size(),f.now));
	assert(!f.manager.prepareRecord(1,Fixture::Https,f.record.data(),f.record.size()-1,f.now));
	settingKeys=1; assert(!f.prepare()); settingKeys=ConfigApprovalKeys;
	const auto target=f.start();
	assert(!f.manager.beginReauth(2,target,Fixture::Https,f.now));
	assert(!f.manager.commit(2,target,Fixture::Https,f.now,true,true));
	assert(!f.manager.commit(1,target+1,Fixture::Https,f.now,true,true));
	assert(!f.commit(target)); assert(!applied);
}
void testCommit(){
	Fixture f; f.login(); auto target=f.start(); f.grant(target);
	// 予約済み候補と異なる本文による差替えを拒否する。
	assert(encodeFidoPresence(f.record,{{PresenceMode::Key,2,0}},settingKeys)); assert(!f.prepare());
	const auto oldGeneration=f.access.generation();
	assert(f.commit(target) && applied==1 && f.settings.policy().presence.keys==1 && last.presence.keys==1);
	assert(f.access.mode()==ManagerMode::Restricted && f.access.generation()!=oldGeneration && !f.owner.authenticated(1,f.now));
	assert(!f.commit(target) && !f.prepare() && applied==1);
}
void testCancellation(){
	for(unsigned reason=0;reason<8;++reason){
		Fixture f; f.login(); const auto target=f.start(); f.grant(target);
		switch(reason){
		case 0: assert(!f.commit(target,false,true)); break;
		case 1: assert(!f.commit(target,true,false)); break;
		case 2: f.now+=30000; break;
		case 3: f.manager.channelClosed(1); break;
		case 4: { const auto id=f.coordinator.beginFido(); assert(id && f.coordinator.finishFido(id)); break; }
		case 5: f.access.connectionChanged(); break;
		case 6: settingKeys=1; break;
		case 7: applyOk=false; break;
		}
		assert(!f.commit(target) && applied==0 && f.settings.policy().presence.keys==FidoPolicy.keys);
		assert(!f.commit(target) && !f.coordinator.writeActive());
	}
}
void testInFlightAuthentication(){
	Fixture f; f.login(); auto target=f.start(); auto attempt=f.reauth(target);
	auto ticket=f.coordinator.beginAuthentication(1,Fixture::Https,attempt,f.now);
	assert(ticket && !f.commit(target) && !f.coordinator.canContinue(ticket,f.now));
	assert(!f.owner.complete(1,attempt,true,f.now) && f.coordinator.finishAuthentication(ticket,false));
	assert(!f.commit(target) && !applied);
	target=f.start(); f.grant(target); assert(f.commit(target) && applied==1);
}
}
int main(){ testAccess(); testCommit(); testCancellation(); testInFlightAuthentication(); }
