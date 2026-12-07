#include <manager_http_enrollment.hpp>
#include <manager_vault_mbedtls.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using H=ManagerHttpStatus; using C=EnrollmentCommit; using P=EnrollmentStoreState; using T=ManagerTransport; using M=ManagerMode;
struct Store {
	P state=P::Virgin; C result=C::Saved; InitialOwnerRecord record{}; unsigned writes=0; bool race=false;
	P initialState(){ return state; }
	template<class Guard> C commitInitial(const InitialOwnerRecord& candidate,Guard guard){
		if(race || state!=P::Virgin){ return C::Conflict; }
		if(!guard()){ return C::Denied; }
		++writes; if(result==C::Saved){ record=candidate; state=P::Occupied; } return result;
	}
};
struct Port {
	std::uint32_t now=100,generation=0; bool live=true,ready=true,permit=true,randomOk=true; unsigned serial=1;
	std::uint32_t clock(){ return now; }
	bool connected(std::uint64_t channel,std::uint32_t gen){ return live && channel==1 && gen==generation; }
	bool random(std::uint8_t* p,std::size_t n){ if(!randomOk){ return false; } for(std::size_t i=0;i<n;++i){ p[i]=static_cast<std::uint8_t>(serial++); } return true; }
	bool writeReady(){ return ready; }
	bool writePermitted(){ return permit; }
};
struct Fixture {
	ManagerAccess access{{true,true,false}}; ManagerOwnerSession owner{access}; ManagerWriteCoordinator coordinator{access,owner}; Store store; Port port; VaultMbedTlsAead aead;
	ManagerEnrollment<Store,VaultMbedTlsAead> enrollment{access,store,aead,8};
	ManagerHttpEnrollment<decltype(enrollment),Store,Port> api{access,owner,coordinator,enrollment,store,port,ManagerKdfMin};
	ManagerHttpRoute routes[1]{api.route()}; ManagerHttpRouter<1> router{access,routes}; ManagerHttpPeer peer{1,0,T::VerifiedHttps,true,0};
	std::array<std::uint8_t,128> out{}; std::array<std::uint8_t,8> id{}; SecretBuffer<32> token; std::size_t written=0; std::uint64_t physical=0;
	Fixture(){ mode(M::Secure); }
	void mode(M mode){ CHECK(access.select(mode,true)); port.generation=peer.generation=access.generation(); peer.transport=mode==M::Basic?T::Http:T::VerifiedHttps; }
	H call(const char* path,const std::uint8_t* data=nullptr,std::size_t n=0){ ++peer.connection; out.fill(0xff); return router.dispatch({true,{path,std::strlen(path)},{reinterpret_cast<const char*>(data),n}},peer,port.now,out.data(),out.size(),written); }
	void ack(bool success=true){ router.responseComplete(peer.connection,success,port.now); out.fill(0); }
	H prepare(){ auto r=call("/api/v1/owner-enrollment-prepare"); if(r==H::Ok){ CHECK(written==8); std::copy_n(out.begin(),8,id.begin()); } return r; }
	H begin(){ SecretBuffer<23> body; std::copy(id.begin(),id.end(),body.data()); std::memcpy(body.data()+8,"test passphrase",15); auto r=call("/api/v1/owner-enrollment-begin",body.data(),body.size()); if(r==H::Ok){ CHECK(written==32); std::copy_n(out.begin(),32,token.data()); } return r; }
	H confirm(bool good=true){ SecretBuffer<40> body; std::copy(id.begin(),id.end(),body.data()); std::copy_n(token.data(),32,body.data()+8); if(!good){ body.data()[8]^=1; } auto r=call("/api/v1/owner-enrollment-confirm",body.data(),body.size()); if(r==H::Ok){ CHECK(written==8 && !std::equal(id.begin(),id.end(),out.begin())); std::copy_n(out.begin(),8,id.begin()); } return r; }
	H commit(){ return call("/api/v1/owner-enrollment-commit",id.data(),id.size()); }
	H status(){ return call("/api/v1/owner-enrollment-status",id.data(),id.size()); }
	void approve(){ CHECK(coordinator.physical(++physical,port.now)); }
	void first(){ CHECK(prepare()==H::Ok); ack(); approve(); CHECK(begin()==H::Ok); ack(); }
	void final(){ first(); CHECK(confirm()==H::Ok); ack(); approve(); CHECK(commit()==H::Ok && out[0]==1); }
};
void testSuccess(){
	Fixture f; CHECK(!f.coordinator.physicalTarget(f.port.now).target);
	f.first(); CHECK(!f.store.writes && !f.owner.authenticated(1,f.port.now));
	CHECK(f.confirm()==H::Ok); f.ack(); CHECK(!f.coordinator.physical(f.physical,f.port.now));
	f.approve(); CHECK(f.commit()==H::Ok && f.written==1 && f.out[0]==1 && !f.store.writes);
	f.api.advance(); CHECK(!f.store.writes); f.ack(); f.port.ready=false; f.api.advance(); CHECK(!f.store.writes);
	CHECK(f.status()==H::Ok && f.out[0]==1); f.ack(); f.port.ready=true; f.api.advance(); CHECK(f.store.writes==1 && f.store.state==P::Occupied);
	CHECK(!f.coordinator.writeActive() && !f.owner.authenticated(1,f.port.now));
	CHECK(f.status()==H::Ok && f.out[0]==2); f.ack(); f.api.advance(); CHECK(f.store.writes==1);
	CHECK(f.prepare()==H::Denied); f.ack();
	SecretBuffer<32> ownerKey,recoveryKey,dekA,dekB; VaultBinding binding; binding.generation=1; std::copy_n(f.store.record.keys.data()+6,16,binding.vault.begin()); VaultKeySlots slots;
	CHECK(verifyManagerCredential(f.store.record.credential,1,reinterpret_cast<const std::uint8_t*>("test passphrase"),15,&ownerKey)==ManagerVerifyResult::Match);
	CHECK(decodeVaultSlots(slots,binding,f.store.record.keys.data(),f.store.record.keys.size()) && deriveRecoveryWrappingKey(f.token,recoveryKey));
	CHECK(unwrapVaultKey(dekA,slots.owner,binding,ownerKey,f.aead) && unwrapVaultKey(dekB,slots.recovery,vault_recovery_detail::recoveryBinding(binding),recoveryKey,f.aead) && !std::memcmp(dekA.data(),dekB.data(),32));
}
void testDenials(){
	Fixture f;
	f.mode(M::Basic); CHECK(f.prepare()==H::Denied); f.ack(); f.mode(M::Secure);
	for(auto state:{P::Occupied,P::Unavailable}){ f.store.state=state; CHECK(f.prepare()==H::Denied); f.ack(); }
	f.store.state=P::Virgin;
	CHECK(f.prepare()==H::Ok); f.ack(false); CHECK(f.begin()==H::Denied); f.ack(); CHECK(!f.store.writes);
	CHECK(f.prepare()==H::Ok); f.ack(); CHECK(f.begin()==H::Denied); f.ack();
	CHECK(f.prepare()==H::Ok); f.ack(); f.approve(); f.port.randomOk=false; CHECK(f.begin()==H::Denied); f.ack(); f.port.randomOk=true;
	CHECK(f.prepare()==H::Ok); f.ack(); f.approve(); CHECK(f.begin()==H::Ok); f.ack(false); CHECK(f.confirm()==H::Denied); f.ack();
	f.first(); f.peer.channel=2; CHECK(f.confirm()==H::Denied); f.ack(); f.peer.channel=1; CHECK(f.confirm(false)==H::Denied); f.ack();
	f.first(); const auto fid=f.coordinator.beginFido(); CHECK(fid && f.coordinator.finishFido(fid)); CHECK(f.confirm()==H::Denied); f.ack();
	f.first(); CHECK(f.confirm()==H::Ok); f.ack(); CHECK(f.commit()==H::Denied); f.ack();
	f.final(); f.ack(false); f.api.advance(); CHECK(!f.store.writes && !f.coordinator.writeActive());
	f.final(); f.ack(); f.port.live=false; f.api.advance(); f.port.live=true; CHECK(!f.store.writes && !f.coordinator.writeActive());
	f.final(); f.ack(); f.port.now+=30000; f.api.advance(); CHECK(!f.store.writes && !f.coordinator.writeActive());
	f.final(); f.ack(); f.port.permit=false; f.api.advance(); CHECK(!f.store.writes && f.status()==H::Ok && f.out[0]==3); f.ack(); f.port.permit=true;
	f.final(); f.ack(); f.store.state=P::Occupied; f.api.advance(); CHECK(!f.store.writes && f.status()==H::Ok && f.out[0]==3); f.ack(); f.store.state=P::Virgin;
	f.final(); f.ack(); CHECK(f.call("/api/v1/owner-enrollment-cancel",f.id.data(),f.id.size())==H::Ok && f.out[0]==3); f.ack(); f.api.advance(); CHECK(!f.store.writes && !f.coordinator.writeActive());
	f.final(); f.ack(); f.store.result=C::Uncertain; f.api.advance(); CHECK(f.store.writes==1 && f.status()==H::Ok && f.out[0]==4); f.ack();
	CHECK(f.prepare()==H::Denied); f.ack(); f.api.advance(); CHECK(f.store.writes==1);
}
int main(){ testSuccess(); testDenials(); std::cout<<"manager HTTP enrollment tests PASS\n"; }
