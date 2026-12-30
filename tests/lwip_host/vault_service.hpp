#pragma once
#include "../large_vault_fixture.hpp"
#include "../../keycore/platform/rp2350/vault_owner_log.hpp"
#include <mbedtls/ctr_drbg.h>

// 0096の実lwIP試験だけで使う。Flash・アンカー・所有者入力の権限はテスト用のメモリ内で代替する。
namespace vault_tls_test {
using namespace large_fixture;
using Peer=ManagerClientPeer;
using Scope=ManagerClientScope;
using Resource=ManagerClientResource;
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
struct OwnerService:Service {
	explicit OwnerService(const Fixture& f):Service(f){ scope.purpose=AnchorPurpose::Owner; }
};
struct PasswordPort {
	using Owner=VaultOwnerLog<Flash,OwnerService>;
	Fixture input;
	DeviceKeys keys;
	Service service{input};
	Storage storage;
	Trial trial{input,keys,storage,service};
	VaultPassword<2,Trial::Vault> port;
	OwnerService authority{input};
	Storage control;
	Flash flash{control};
	Owner owner{flash,authority,keys,authority.scope,session(trial.rng),input.vault,5};
	bool allow=true,wrong=false,slow=false;
	unsigned opens=0,issued=0;
	std::uint64_t kdfMicros=0;
	Word generation=1,authorized=0;
	// 実際の復旧キー交付を行わない。
	static bool confirm(const VaultBinding& b,const Key& token){
		return b.generation && vault_wrap_detail::nonzero(token);
	}
	bool put(Word expected,const Key& data){
		auto update=[&](const Key& dek){
			if(expected==1 && trial.vault.initialize(dek,trial.guard)!=S::Ok){ return false; }
			vd::Format::Records fields{{{1,input.vault.data(),16},{2},{3,data.data(),32},{4}}};
			return trial.vault.put(expected,7,fields,H::Discard,dek,trial.guard)==S::Ok;
		};
		return owner.use(generation,password().data(),32,std::ref(trial.guard),update);
	}
	bool rotate(){
		if(generation!=1 || !owner.change(generation,input.factor.data(),32,input.dek.data(),32,ManagerKdfMin,
			trial.rng,trial.guard,confirm)){ return false; }
		++generation;
		return true;
	}
	const Key& password() const{ return generation==1?input.factor:input.dek; }
	Owner::Status status(){
		Owner::Status s;
		REQUIRE(owner.status(s,trial.guard));
		return s;
	}
	bool current(){
		Owner::Status s;
		return authorized && owner.status(s,trial.guard) && s.generation==authorized && s.attempts;
	}
	explicit PasswordPort(ManagerAccess& access):port(access,trial.vault){
		REQUIRE(keys.start(boot(input.enrollment.device),input.enrollment,input.page));
		auto virgin=[](){ return true; };
		REQUIRE(owner.enroll(input.factor.data(),32,ManagerKdfMin,trial.rng,trial.guard,virgin,confirm));
		REQUIRE(put(1,input.other) && authority.head.revision==3);
	}
	template<class Live,class Load> bool open(const Peer& p,Word& clock,mbedtls_ctr_drbg_context& drbg,Live live,Load load){
		using Clock=std::chrono::steady_clock;
		++opens; authorized=0;
		const auto expected=generation;
		VaultDataBinding target{input.vault,7,2};
		Approval approval{p,target,allow};
		auto rng=[&](Byte* out,std::size_t n){ return !mbedtls_ctr_drbg_random(&drbg,out,n); };
		auto authorize=[&](auto guard,auto use){
			auto started=Clock::now();
			const auto& value=wrong?input.other:password();
			return owner.use(expected,value.data(),32,guard,[&](const Key& dek){
				const auto us=std::chrono::duration_cast<std::chrono::microseconds>(Clock::now()-started).count();
				kdfMicros+=us;
				clock+=slow?5000:static_cast<Word>(us/1000);
				return use(dek);
			});
		};
		const bool ok=port.open(p,target,{5000,10000},[&](){ return clock; },live,load,approval,authorize,rng);
		if(ok){ REQUIRE(approval.used); ++issued; authorized=expected; }
		return ok;
	}
};
}
