#include "lwip_host/vault_service.hpp"

namespace {
using namespace vault_tls_test;
using Registry=ManagerClientRegistry<2>;
using Port=VaultPassword<2,Trial::Vault>;
struct Attempts {
	ManagerAttemptRecord state{7,1,5};
	bool load(ManagerAttemptRecord& out){ out=state; return true; }
	bool replace(const ManagerAttemptRecord& before,const ManagerAttemptRecord& after){
		if(!(before==state)){ return false; }
		state=after; return true;
	}
};
struct Sample {
	Fixture input;
	DeviceKeys keys;
	Service service{input};
	Storage storage;
	Trial trial{input,keys,storage,service};
	VaultPassword<2,Trial::Vault> port;
	VaultOwner::Record owner;
	Attempts attempts;
	ManagerAttemptBudget<Attempts> budget{attempts,5};
	explicit Sample(ManagerAccess& access):port(access,trial.vault){
		REQUIRE(keys.start(boot(input.enrollment.device),input.enrollment,input.page));
		REQUIRE(VaultOwner::create(owner,keys,input.binding(),ManagerKdfMin,input.factor.data(),32,input.dek,trial.rng));
		REQUIRE(trial.vault.initialize(input.dek,trial.guard)==S::Ok);
		REQUIRE(trial.put(1,7,input.other)==S::Ok);
	}
};
void owner(Sample& p){
	auto& f=p.input;
	auto guard=[](){ return true; };
	auto use=[&](const Key& dek){ return !mbedtls_ct_memcmp(dek.data(),f.dek.data(),32); };
	auto auth=[&](const VaultOwner::Record& r,const Key& password){
		return VaultOwner::authenticate(r,p.keys,f.binding(),password.data(),32,p.budget,guard,use);
	};
	auto bad=p.owner;
	bad.wrapped.binding.generation++;
	REQUIRE(!auth(bad,f.factor) && p.attempts.state.revision==1);
	bad=p.owner; bad.verifier.record.bytes.back()^=1;
	REQUIRE(!auth(bad,f.factor) && p.attempts.state.remaining==4);
	bad=p.owner; bad.iterations=ManagerKdfMin-1;
	REQUIRE(!auth(bad,f.factor) && p.attempts.state.remaining==3);
	bad=p.owner; bad.salt[0]^=1;
	REQUIRE(!auth(bad,f.factor) && p.attempts.state.remaining==2);
	REQUIRE(!auth(p.owner,f.other) && p.attempts.state.remaining==1);
	REQUIRE(auth(p.owner,f.factor) && p.attempts.state.remaining==5);
	bad=p.owner; bad.wrapped.tag[0]^=1;
	REQUIRE(!auth(bad,f.factor));
	p.attempts.state.remaining=0;
	REQUIRE(!auth(p.owner,f.factor));
}
void boundary(ManagerAccess& access,Sample& p){
	auto& input=p.input;
	auto& t=p.trial;
	Registry::Image image;
	Peer peer{{{1}},5,access.generation(),ManagerTransport::PairedEncrypted};
	REQUIRE(Registry::add(Registry::initial(),peer.fingerprint,Resource::Password,7,image));
	auto live=[&](const Peer& x){ return x.fingerprint==peer.fingerprint && x.channel==peer.channel; };
	auto load=[&](Registry::Image& result){ result=image; return true; };
	auto guard=[](){ return true; };
	auto& port=p.port;
	SecretBuffer<256> marker;
	t.rng(marker.data(),marker.size());
	vd::Format::Records fields{{{1,input.vault.data(),16},{2},{3,marker.data(),marker.size()},{4}}};
	REQUIRE(t.vault.put(2,7,fields,H::Discard,input.dek,guard)==S::Ok);
	Word clock=100;
	auto now=[&](){ return clock; };
	const VaultDataBinding b{input.vault,7,3};
	// 一件の保持と出力の境界を独立して検査するための合成済み認証。
	auto authorize=[&](auto allowed,auto use){ return allowed() && use(input.dek); };
	Approval ok{peer,b};
	auto issue=[&](Approval& a){ return port.open(peer,b,{500,1000},now,live,load,a,authorize,t.rng); };
	auto grant=[&](){ Approval a{peer,b}; REQUIRE(issue(a) && a.used); };
	std::array<Byte,256> out{};
	std::size_t size=0;
	auto read=[&](std::uint64_t target,std::size_t n){
		out.fill(0); size=123;
		const auto accepted=port.read(peer,ManagerOperation::ReadPassword,target,out.data(),n,size,now,live,load,guard);
		if(!accepted){ REQUIRE(size==0 && vd::zero(out.data(),out.size())); }
		return accepted;
	};
	for(unsigned i=0;i<7;++i){
		auto a=ok;
		switch(i){
		case 0: ++a.p.channel; break;
		case 1: ++a.p.generation; break;
		case 2: ++a.p.fingerprint[0]; break;
		case 3: ++a.target.record; break;
		case 4: ++a.target.generation; break;
		case 5: ++a.target.vault[0]; break;
		case 6: a.used=true; break;
		}
		REQUIRE(!issue(a) && !read(7,256));
	}
	t.rng.fail=t.rng.calls+1;
	REQUIRE(!issue(ok) && !read(7,256));
	grant();
	REQUIRE(!read(7,255) && !read(7,256));
	grant();
	REQUIRE(!read(UINT64_C(0x100000007),256));
	REQUIRE(read(7,256) && size==256 && !mbedtls_ct_memcmp(out.data(),marker.data(),size));
	REQUIRE(!read(7,256));
	grant(); clock+=500; REQUIRE(!read(7,256));
	grant(); port.close(); REQUIRE(!read(7,256));
	grant(); REQUIRE(Registry::revoke(image,1,image));
	REQUIRE(!read(7,256));
	REQUIRE(Registry::add(image,peer.fingerprint,Resource::Password,7,image));
	REQUIRE(!read(7,256));
}
}
int main(){
	ManagerAccess access({true,true,true});
	REQUIRE(access.select(ManagerMode::Paired,true));
	Sample p(access);
	owner(p);
	boundary(access,p);
	std::cout<<"Vault owner attempts, grants, generation, one-use delivery, capacity and revocation PASS\n";
}
