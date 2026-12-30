#pragma once
#include "../large_vault_fixture.hpp"
#include "../../keycore/platform/rp2350/vault_password.hpp"
#include <mbedtls/ctr_drbg.h>

// 0096の実lwIP試験だけで使う。試行記録と所有者入力の権限はテスト用のメモリ内で代替する。
namespace vault_tls_test {
using namespace large_fixture;
using Peer=ManagerClientPeer;
using Scope=ManagerClientScope;
using Resource=ManagerClientResource;
struct Attempts {
	ManagerAttemptRecord state{7,1,5};
	bool load(ManagerAttemptRecord& out){ out=state; return true; }
	bool replace(const ManagerAttemptRecord& before,const ManagerAttemptRecord& after){
		if(!(before==state)){ return false; }
		state=after; return true;
	}
};
struct Approval {
	Peer p;
	VaultDataBinding target;
	bool authorized=true,used=false;
	bool valid(const Peer& peer,const Scope& s,const VaultDataBinding& b){
		return authorized && p.channel==peer.channel && p.generation==peer.generation && p.fingerprint==peer.fingerprint &&
			s.client==1 && s.registration==1 && s.resource==Resource::Password && s.record==7 &&
			b.vault==target.vault && b.record==target.record && b.generation==target.generation;
	}
	bool consume(const Peer& peer,const Scope& s,const VaultDataBinding& b){
		if(used || !valid(peer,s,b)){ return false; }
		used=true; return true;
	}
};
struct PasswordPort {
	Fixture input;
	DeviceKeys keys;
	Service service{input};
	Storage storage;
	Trial trial{input,keys,storage,service};
	VaultPassword<2,Trial::Vault> port;
	VaultOwner::Record owner;
	Attempts attempts;
	ManagerAttemptBudget<Attempts> budget{attempts,5};
	bool allow=true,wrong=false,slow=false;
	unsigned opens=0,issued=0;
	std::uint64_t kdfMicros=0;
	explicit PasswordPort(ManagerAccess& access):port(access,trial.vault){
		REQUIRE(keys.start(boot(input.enrollment.device),input.enrollment,input.page));
		REQUIRE(VaultOwner::create(owner,keys,input.binding(),ManagerKdfMin,input.factor.data(),32,input.dek,trial.rng));
		REQUIRE(trial.vault.initialize(input.dek,trial.guard)==S::Ok);
		REQUIRE(trial.put(1,7,input.other)==S::Ok);
	}
	template<class Live,class Load> bool open(const Peer& p,Word& clock,mbedtls_ctr_drbg_context& drbg,Live live,Load load){
		using Clock=std::chrono::steady_clock;
		++opens;
		VaultDataBinding target{input.vault,7,2};
		Approval approval{p,target,allow};
		auto rng=[&](Byte* out,std::size_t n){ return !mbedtls_ctr_drbg_random(&drbg,out,n); };
		auto authorize=[&](auto guard,auto use){
			auto started=Clock::now();
			auto& password=wrong?input.other:input.factor;
			return VaultOwner::authenticate(owner,keys,input.binding(),password.data(),32,budget,guard,[&](const Key& dek){
				const auto us=std::chrono::duration_cast<std::chrono::microseconds>(Clock::now()-started).count();
				kdfMicros+=us;
				clock+=slow?5000:static_cast<Word>(us/1000);
				return use(dek);
			});
		};
		const bool ok=port.open(p,target,{5000,10000},[&](){ return clock; },live,load,approval,authorize,rng);
		if(ok){ REQUIRE(approval.used); ++issued; }
		return ok;
	}
};
}
