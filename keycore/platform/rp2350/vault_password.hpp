#pragma once
#include "large_vault.hpp"
#include "../../auth/secret/manager_credential.hpp"
#include "../../auth/transport/manager_client_unlock.hpp"

namespace keycore { namespace rp2350 {
// 0096。資格情報の塩・KDF設定・世代・暗号化した照合値とラップは最新の認証済み記録にまとめて置く。
// この構造体はメモリ内の候補であり、構造体の生バイトを永続化しない。
class VaultOwner {
	using Key=SecretBuffer<32>;
	using Word=std::uint32_t;
	using Byte=std::uint8_t;
	struct Plain {
		ManagerCredential c;
		~Plain(){ mbedtls_platform_zeroize(&c,sizeof c); }
	};
	static VaultDataBinding verifierBinding(const VaultBinding& b){ return {b.vault,1,b.generation}; }
public:
	struct Record {
		std::array<Byte,16> salt{};
		Word iterations=0;
		DeviceKeys::VerifierImage verifier{};
		WrappedVaultKey wrapped{};
	};
	template<class Rng> static bool create(Record& out,DeviceKeys& d,const VaultBinding& binding,
			Word iterations,const Byte* password,std::size_t size,const Key& dek,Rng& rng){
		Record candidate;
		Plain plain;
		Key verifier,factor;
		if(binding.purpose!=VaultUnlock::Owner || !vault_wrap_detail::valid(binding) ||
			!createManagerCredential(plain.c,binding.generation,iterations,password,size,
				[&](Byte* p,std::size_t n){ return rng(p,n); },&factor)){ return false; }
		std::copy_n(plain.c.verifier.data(),32,verifier.data());
		candidate.iterations=plain.c.iterations;
		candidate.salt=plain.c.salt;
		if(!d.protect(candidate.verifier,verifierBinding(binding),verifier,rng) ||
			!d.wrap(candidate.wrapped,binding,factor,dek,rng)){ return false; }
		out=candidate;
		return true;
	}
	// パスワードはSecure側の一時入力。検証前に試行権を確保し、確定した照合結果の後でのみDEKを使用する。
	template<class Budget,class Guard,class Use> static bool authenticate(const Record& r,DeviceKeys& d,const VaultBinding& binding,
			const Byte* password,std::size_t size,Budget& budget,Guard guard,Use use){
		if(binding.purpose!=VaultUnlock::Owner || !vault_wrap_detail::valid(binding) ||
			!vault_wrap_detail::same(r.wrapped.binding,binding)){ return false; }
		Key factor,dek;
		const auto result=budget.attempt(guard,[&](Word generation){
			Plain plain;
			Key verifier;
			if(generation!=binding.generation || !d.recover(verifier,verifierBinding(binding),r.verifier)){ return ManagerVerifyResult::Error; }
			plain.c.version=1;
			plain.c.generation=generation;
			plain.c.iterations=r.iterations;
			plain.c.salt=r.salt;
			std::copy_n(verifier.data(),32,plain.c.verifier.data());
			return verifyManagerCredential(plain.c,generation,password,size,&factor);
		});
		if(result!=ManagerAttemptResult::Accepted || !guard() || !d.unwrap(dek,r.wrapped,binding,factor)){ return false; }
		factor.clear();
		return guard() && use(static_cast<const Key&>(dek));
	}
};

// Pairedは許可した一件だけを取得できる。接続中はその一件を再暗号化した画像と専用の短命鍵のみを保持する。
// 承認入力・試行権・所有者の認証はすべてSecure側。非Secureから平文やDEKを渡す入口は持たない。
template<std::size_t Slots,class Vault> class VaultPassword {
	using Key=SecretBuffer<32>;
	using Word=std::uint32_t;
	using Byte=std::uint8_t;
	using Peer=ManagerClientPeer;
	using Scope=ManagerClientScope;
	using Resource=ManagerClientResource;
	using Registry=ManagerClientRegistry<Slots>;
	static constexpr std::size_t Capacity=256;
	static constexpr std::size_t Size=Capacity+2;
	ManagerClientUnlock<Slots> unlock_;
	Vault& vault_;
	VaultDataBinding binding_{};
	VaultDataImage<Size> pending_{};
	VaultMbedTlsAead aead_;
	bool delivered_=false;
	// useに渡す証拠も同じ登録・接続・保管庫・世代・レコードの組に拘束する。
	template<class Guard,class Approval> struct Permit {
		const VaultDataBinding& binding;
		const Peer& peer;
		const Scope& scope;
		Guard& guard;
		Approval& approval;
		bool operator()(){ return guard(); }
		bool bound(const AnchorId& v,Word generation,unsigned id){
			return binding.vault==v && binding.generation==generation && binding.record==id && scope.record==id && guard();
		}
		bool consume(const AnchorId& v,Word generation,unsigned id){
			return bound(v,generation,id) && approval.consume(peer,scope,binding);
		}
	};
public:
	VaultPassword(ManagerAccess& access,Vault& vault):unlock_(access),vault_(vault){}
	VaultPassword(const VaultPassword&)=delete;
	VaultPassword& operator=(const VaultPassword&)=delete;
	void close(){ unlock_.lock(); binding_={}; pending_={}; delivered_=false; }
	// authorizeは認証された所有者のDEKをコールバック内でのみ渡す。鍵の返却や再入は禁止する。
	template<class Clock,class Live,class Load,class Approval,class Authorize,class Rng>
	bool open(const Peer& peer,VaultDataBinding target,SecretLeaseLimits limits,Clock now,Live live,Load load,
			Approval& approval,Authorize authorize,Rng& rng){
		close();
		if(!vault_data_detail::valid(target) || target.record>Vault::capacity()){ return false; }
		auto approved=[&](const Peer& p,const Scope& s){ return approval.valid(p,s,target); };
		const bool ok=unlock_.unlock(peer,Resource::Password,target.record,limits,now,live,load,approved,
			[&](const Scope& scope,Key& key){
				const auto started=now();
				auto guard=[&](){
					typename Registry::Image image;
					Scope current;
					return live(peer) && now()-started<limits.idle && load(image) && Registry::find(image,peer.fingerprint,current) &&
						managerClientScopeAllows(current,{scope,peer.channel,peer.generation},peer.channel,peer.generation) &&
						approved(peer,scope);
				};
				Permit<decltype(guard),Approval> permit{target,peer,scope,guard,approval};
				bool issued=false;
				const bool accepted=authorize(guard,[&](const Key& dek){
					if(issued || !guard()){ return false; }
					const auto status=vault_.use(target.generation,target.record,dek,permit,[&](const Byte* p,std::size_t n){
						SecretBuffer<Size> plain;
						if(!n || n>Capacity || !rng(key.data(),key.size()) || !permit()){ return false; }
						plain.data()[0]=static_cast<Byte>(n); plain.data()[1]=static_cast<Byte>(n>>8);
						std::copy_n(p,n,plain.data()+2);
						return sealVaultData(pending_,target,key,plain,aead_,rng);
					});
					issued=status==VaultStatus::Ok;
					return issued;
				});
				return accepted && issued && guard();
			});
		if(!ok){ close(); return false; }
		binding_=target;
		return true;
	}
	template<class Live,class Load> std::uint64_t lease(const Peer& peer,Resource kind,std::uint64_t id,Word now,Live live,Load load){
		if(kind!=Resource::Password || id!=binding_.record || !id){ return 0; }
		const auto serial=unlock_.lease(peer,kind,id,now,live,load);
		if(!serial || !vault_.matchesGeneration(binding_.generation)){ close(); return 0; }
		return serial;
	}
	template<class Clock,class Live,class Load,class Guard>
	bool read(const Peer& peer,ManagerOperation op,std::uint64_t id,Byte* out,std::size_t cap,std::size_t& size,
			Clock now,Live live,Load load,Guard guard){
		size=0;
		if(delivered_ || op!=ManagerOperation::ReadPassword || !out || !cap){ return false; }
		const auto serial=lease(peer,Resource::Password,id,now(),live,load);
		if(!serial){ return false; }
		SecretBuffer<Size> plain;
		delivered_=true;
		const bool ok=unlock_.use(peer,Resource::Password,id,serial,now,live,load,guard,[&](const Key& key,auto current){
			return current() && vault_data_detail::openScratch(plain,binding_,key,pending_.bytes.data(),pending_.bytes.size(),aead_);
		});
		pending_={};
		const auto n=static_cast<std::size_t>(plain.data()[0])+(static_cast<std::size_t>(plain.data()[1])<<8);
		if(!ok || !n || n>Capacity || n>cap || !vault_directory::zero(plain.data()+2+n,Capacity-n) ||
			!guard() || lease(peer,Resource::Password,id,now(),live,load)!=serial){ close(); return false; }
		std::copy_n(plain.data()+2,n,out);
		size=n;
		return true;
	}
};
}}
