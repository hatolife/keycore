#pragma once
#include "firmware_recovery.hpp"
#include "isolation.hpp"
#include "../../auth/secret/independent_anchor.hpp"
#include "../../auth/secret/manager_vault_data.hpp"
#include "../../auth/secret/manager_vault_mbedtls.hpp"
#include "../../auth/secret/manager_vault_wrap.hpp"

namespace keycore { namespace rp2350 {
// 0093。Secure起動処理が署名・対象・最新性を検査した記録だけを受け取る。
// BOOTSEL・外部Flash単独・非Secureの入力から組み立てない。
struct DeviceBoot {
	Isolation::Result isolation=Isolation::Result::Boot;
	RollbackFloor floor{};
	BootRecord record{};
	std::array<BankImage,2> verified{};
	BankImage running{};
	AnchorId device{};
	bool ready() const{
		return device!=AnchorId{} && isolation==Isolation::Result::Match && record.phase==BootPhase::Stable &&
			FirmwareRecovery::boot(record,floor,verified).action==BootAction::Current && running==record.current;
	}
};
struct DeviceEnrollment {
	AnchorId device{}, key{};
	std::uint32_t generation=0;
	std::array<std::uint8_t,32> confirmation{};
	bool valid() const{
		return device!=AnchorId{} && key!=AnchorId{} && key!=device && generation && confirmation!=decltype(confirmation){};
	}
};
struct RootPage {
	// 専用ページを確保した場合の検査用候補。全16行は同一の有効化条件を持つECC行。
	std::uint32_t page=0, lock0=0, lock1=0, software=0;
	std::uint32_t page62Lock0=0,page63Lock0=0;
	bool verified=false;
	bool protectedAs(std::uint32_t access) const{
		// E28により他のロック語のKEY_*も確認する。多数決で不一致を隠さない。
		return verified && page==16 && lock0==0 && lock1==0x3d3d3du && software==access &&
			page62Lock0==0 && page63Lock0==0;
	}
};

// 単一のSecureタスク内で使用する。鍵素材の汎用的な読出し・任意の鍵導出・NSC入口は提供しない。
class DeviceKeys {
	using Key=SecretBuffer<32>;
	using Byte=std::uint8_t;
	enum class Use:Byte { Confirm=1, Owner, Tls, Log, Verifier, Se050, ElementTable, Credential };
	enum class State { Fresh, Starting, Ready, Busy, Stopped };
	State state_=State::Fresh;
	DeviceEnrollment identity_{};
	Key master_;
	static const mbedtls_md_info_t* sha(){ return mbedtls_md_info_from_type(MBEDTLS_MD_SHA256); }
	static bool present(const Key& value){ return vault_data_detail::nonzero(value.data(),value.size()); }
	static bool extract(Key& prk,const Key& raw,const DeviceEnrollment& e){
		std::array<Byte,41> salt{{'K','C','R','5',1}};
		std::copy(e.device.begin(),e.device.end(),salt.begin()+5);
		std::copy(e.key.begin(),e.key.end(),salt.begin()+21);
		vault_data_detail::put32(salt.data()+37,e.generation);
		Byte varied=0;
		for(unsigned i=1;i<raw.size();++i){ varied|=raw.data()[i]^raw.data()[0]; }
		return varied && sha() && !mbedtls_hkdf_extract(sha(),salt.data(),salt.size(),raw.data(),raw.size(),prk.data()) && present(prk);
	}
	static bool derive(Key& result,const Key& master,Use use,const AnchorId& id={},std::uint32_t object=0,
			std::uint32_t generation=0,Byte purpose=0){
		std::array<Byte,31> info{{'K','C','K','5',1,static_cast<Byte>(use),purpose}};
		std::copy(id.begin(),id.end(),info.begin()+7);
		vault_data_detail::put32(info.data()+23,object);
		vault_data_detail::put32(info.data()+27,generation);
		return sha() && !mbedtls_hkdf_expand(sha(),master.data(),master.size(),info.data(),info.size(),result.data(),result.size()) && present(result);
	}
	bool owner(Key& out,const VaultBinding& binding,const Key& factor) const{
		Key salt;
		return binding.purpose==VaultUnlock::Owner && vault_wrap_detail::valid(binding) && present(factor) &&
			derive(salt,master_,Use::Owner,binding.vault,0,binding.generation) &&
			!mbedtls_hkdf_extract(sha(),salt.data(),salt.size(),factor.data(),factor.size(),out.data()) && present(out);
	}
	bool begin(){
		if(state_!=State::Ready){ stop(); return false; }
		state_=State::Busy;
		return true;
	}
	bool end(bool ok){
		if(state_!=State::Busy){ stop(); return false; }
		state_=State::Ready;
		return ok;
	}
	bool matchesLog(const AnchorScope& scope) const{
		return scope.valid() && scope.purpose!=AnchorPurpose::Firmware && scope.device==identity_.device &&
			scope.key==identity_.key && scope.generation==identity_.generation;
	}
	bool mac(const AnchorScope& scope,const Byte* data,std::size_t size,Byte* out){
		if(!out){ return false; }
		std::fill_n(out,32,0);
		if(!begin()){ return false; }
		Key key,tag;
		// 起動後の個体鍵で起動可否を決める記録には署名しない。
		const bool ok=data && size && matchesLog(scope) &&
			derive(key,master_,Use::Log,scope.device,scope.object,scope.generation,static_cast<Byte>(scope.purpose)) &&
			!mbedtls_md_hmac(sha(),key.data(),key.size(),data,size,tag.data()) && present(tag);
		if(!end(ok)){ return false; }
		std::copy_n(tag.data(),tag.size(),out);
		return true;
	}
	template<class Rng,std::size_t N>
	bool seal(VaultDataImage<N>& out,const VaultDataBinding& b,const SecretBuffer<N>& clear,Use use,Rng& rng){
		if(!begin()){ return false; }
		VaultMbedTlsAead aead;
		VaultDataImage<N> candidate;
		Key key;
		const bool ok=vault_data_detail::nonzero(clear.data(),N) && derive(key,master_,use,b.vault,b.record,b.generation) &&
			sealVaultData(candidate,b,key,clear,aead,rng);
		if(!end(ok)){ return false; }
		out=candidate;
		return true;
	}
	template<std::size_t N>
	bool open(SecretBuffer<N>& out,const VaultDataBinding& b,const VaultDataImage<N>& image,Use use){
		out.clear();
		if(!begin()){ return false; }
		VaultMbedTlsAead aead;
		Key key;
		SecretBuffer<N> candidate;
		const bool ok=derive(key,master_,use,b.vault,b.record,b.generation) &&
			openVaultData(candidate,b,key,image.bytes.data(),image.bytes.size(),aead) && vault_data_detail::nonzero(candidate.data(),N);
		if(!end(ok)){ return false; }
		std::copy_n(candidate.data(),candidate.size(),out.data());
		return true;
	}
public:
	DeviceKeys()=default;
	DeviceKeys(const DeviceKeys&)=delete;
	DeviceKeys& operator=(const DeviceKeys&)=delete;
	void stop(){ state_=State::Stopped; master_.clear(); identity_={}; }
	// Sourceは固定ページのガード付き対読取りと、リセットまでのアクセス禁止・読戻しを担う。
	// 失敗・再入時も一度読取りを試みたページは必ず閉じ、起動からやり直す。
	template<class Source> bool start(const DeviceBoot& boot,DeviceEnrollment enrollment,Source& source){
		if(state_!=State::Fresh || !boot.ready() || !enrollment.valid() || boot.device!=enrollment.device){ stop(); return false; }
		state_=State::Starting;
		RootPage before{},after{};
		Key raw,prk,confirmation;
		bool ok=source.inspect(before) && before.protectedAs(0xd);
		for(unsigned row=0;ok && state_==State::Starting && row<16;row+=2){
			ok=source.readPair(row,raw.data()+2*row);
		}
		const bool closed=source.denyUntilReset() && source.inspect(after) && after.protectedAs(0xf);
		ok=ok && closed && state_==State::Starting && extract(prk,raw,enrollment);
		raw.clear();
		if(!ok || !derive(confirmation,prk,Use::Confirm) ||
			mbedtls_ct_memcmp(confirmation.data(),enrollment.confirmation.data(),confirmation.size()) ||
			state_!=State::Starting){ stop(); return false; }
		std::copy_n(prk.data(),prk.size(),master_.data());
		identity_=enrollment;
		state_=State::Ready;
		return true;
	}
	// factorは所有者のKDF出力。独立復旧キーには個体依存の制約を加えない。
	template<class Rng> bool wrap(WrappedVaultKey& out,const VaultBinding& binding,const Key& factor,const Key& dek,Rng&& rng){
		if(!begin()){ return false; }
		VaultMbedTlsAead aead;
		Key key;
		WrappedVaultKey candidate;
		const bool ok=owner(key,binding,factor) && mbedtls_ct_memcmp(factor.data(),dek.data(),dek.size())!=0 &&
			wrapVaultKey(candidate,binding,key,dek,aead,rng);
		if(!end(ok)){ return false; }
		out=candidate;
		return true;
	}
	bool unwrap(Key& out,const WrappedVaultKey& record,const VaultBinding& binding,const Key& factor){
		if(&out==&factor){ return false; }
		out.clear();
		if(!begin()){ return false; }
		VaultMbedTlsAead aead;
		Key key,candidate;
		const bool ok=owner(key,binding,factor) && unwrapVaultKey(candidate,record,binding,key,aead);
		if(!end(ok)){ return false; }
		std::copy_n(candidate.data(),candidate.size(),out.data());
		return true;
	}
	// TLS用の秘密値とManager照合値を別々に保護する。展開先もSecure RAMに限る。
	struct TlsImage { VaultDataImage<32> record{}; };
	struct VerifierImage { VaultDataImage<32> record{}; };
	template<class Rng> bool protect(TlsImage& out,const VaultDataBinding& b,const Key& secret,Rng&& rng){
		return seal(out.record,b,secret,Use::Tls,rng);
	}
	template<class Rng> bool protect(VerifierImage& out,const VaultDataBinding& b,const Key& verifier,Rng&& rng){
		return seal(out.record,b,verifier,Use::Verifier,rng);
	}
	bool recover(Key& out,const VaultDataBinding& b,const TlsImage& image){ return open(out,b,image.record,Use::Tls); }
	bool recover(Key& out,const VaultDataBinding& b,const VerifierImage& image){ return open(out,b,image.record,Use::Verifier); }

	// 専用チップ用の認証鍵はse050_device.hppの通信処理だけで展開する。
	template<class Control> class ElementLink;
	template<class Rng> class ElementLog;
	class CredentialIssuer;

	class LogAuth {
		DeviceKeys& keys_;
		const AnchorScope scope_;
	public:
		LogAuth(DeviceKeys& keys,const AnchorScope& scope):keys_(keys),scope_(scope){}
		bool bound() const{
			return keys_.state_==State::Ready && keys_.matchesLog(scope_);
		}
		bool mac(const Byte* data,std::size_t size,Byte* out){ return keys_.mac(scope_,data,size,out); }
	};
};
}}
