#pragma once
#include "manager_tls_identity_candidate.hpp"
#include <manager_owner_anchored_log.hpp>
#include <manager_vault_data.hpp>
namespace keycore {
// TLS鍵専用の暗号化保存。独立アンカー、用途別MAC鍵、専用保護鍵、独立登録記録を外側から供給する。
// 初回だけを扱い、更新・失効・OS信頼登録は別操作とする。通常Flashだけでは物理巻戻し耐性を保証しない。
template<std::size_t Page,class Backend,class Auth,class Anchor,class Aead> class ManagerTlsIdentityStore {
	static constexpr std::size_t Header=56, CertificateMax=1024, KeyMax=256, PlainBytes=Header+CertificateMax+KeyMax;
	using Plain=SecretBuffer<PlainBytes>;
	using Image=VaultDataImage<PlainBytes>;
public:
	using Log=ManagerOwnerAnchoredLog<PlainBytes+vault_data_detail::HeaderSize+vault_data_detail::NonceSize+vault_data_detail::TagSize,Page,Backend,Auth,Anchor>;
private:
	Log& log_; Aead& aead_; const std::uint64_t device_;
	bool uncertain_=false;
	static bool valid(const ManagerTlsRegistration& r,std::uint64_t device){ return device && r.device==device && r.revision && vault_data_detail::nonzero(r.fingerprint.data(),r.fingerprint.size()); }
	static VaultDataBinding binding(const ManagerTlsRegistration& r){
		VaultDataBinding b; b.vault={{'K','C','T','L','S','I','D',1}};
		for(unsigned i=0;i<8;++i){ b.vault[8+i]=static_cast<std::uint8_t>(r.device>>(8*i)); }
		b.record=0x494c544bu; b.generation=r.revision; return b;
	}
	static void put16(std::uint8_t* p,std::size_t n){ p[0]=static_cast<std::uint8_t>(n); p[1]=static_cast<std::uint8_t>(n>>8); }
	static std::size_t get16(const std::uint8_t* p){ return std::size_t(p[0])|(std::size_t(p[1])<<8); }
	static void header(std::uint8_t* p,const ManagerTlsRegistration& r){
		p[0]='K'; p[1]='C'; p[2]='T'; p[3]='I'; p[4]=1;
		for(unsigned i=0;i<8;++i){ p[8+i]=static_cast<std::uint8_t>(r.device>>(8*i)); }
		vault_data_detail::put32(p+16,r.revision); std::copy(r.fingerprint.begin(),r.fingerprint.end(),p+20);
	}
	static bool matches(const ManagerTlsIdentityCandidate& candidate,const ManagerTlsRegistration& r){
		ManagerCertificateFingerprint actual{}; return candidate.device_==r.device && candidate.fingerprint(actual) && actual==r.fingerprint;
	}
	static bool encode(Plain& out,ManagerTlsIdentityCandidate& candidate,const ManagerTlsRegistration& r){
		if(!matches(candidate,r) || !candidate.cert_.raw.len || candidate.cert_.raw.len>CertificateMax){ return false; }
		SecretBuffer<KeyMax> key; const auto n=mbedtls_pk_write_key_der(&candidate.key_,key.data(),key.size());
		if(n<=0 || static_cast<std::size_t>(n)>key.size()){ return false; }
		header(out.data(),r); put16(out.data()+52,candidate.cert_.raw.len); put16(out.data()+54,static_cast<std::size_t>(n));
		std::copy_n(candidate.cert_.raw.p,candidate.cert_.raw.len,out.data()+Header); std::copy_n(key.data()+key.size()-n,n,out.data()+Header+CertificateMax); return true;
	}
	static bool decode(ManagerTlsIdentityCandidate& candidate,const Plain& plain,const ManagerTlsRegistration& r,mbedtls_f_rng_t* rng,void* ctx){
		const auto* p=plain.data(); std::array<std::uint8_t,52> expected{}; header(expected.data(),r);
		const auto cert=get16(p+52),key=get16(p+54);
		if(candidate.ready_ || candidate.device_!=r.device || !rng || !std::equal(expected.begin(),expected.end(),p) || !cert || cert>CertificateMax || !key || key>KeyMax || !std::all_of(p+Header+cert,p+Header+CertificateMax,[](std::uint8_t b){return !b;}) || !std::all_of(p+Header+CertificateMax+key,p+PlainBytes,[](std::uint8_t b){return !b;})){ return false; }
		if(mbedtls_x509_crt_parse_der(&candidate.cert_,p+Header,cert)!=0 || candidate.cert_.raw.len!=cert || mbedtls_pk_parse_key(&candidate.key_,p+Header+CertificateMax,key,nullptr,0,rng,ctx)!=0 || !mbedtls_pk_can_do(&candidate.key_,MBEDTLS_PK_ECDSA) || mbedtls_pk_get_bitlen(&candidate.key_)!=256 || mbedtls_pk_check_pair(&candidate.cert_.pk,&candidate.key_,rng,ctx)!=0){ return candidate.fail(); }
		candidate.ready_=true; if(!matches(candidate,r)){ return candidate.fail(); } return true;
	}
public:
	ManagerTlsIdentityStore(Log& log,Aead& aead,std::uint64_t device):log_(log),aead_(aead),device_(device){}
	ManagerTlsIdentityStore(const ManagerTlsIdentityStore&)=delete;
	ManagerTlsIdentityStore& operator=(const ManagerTlsIdentityStore&)=delete;
	// Confirmは独立経路の現用登録記録照合、Virginは真正な製造状態、Guardは新規物理承認を含む書込み許可とする。
	template<class Confirm,class Virgin,class Guard,class Rng> OwnerLogWrite registerInitial(ManagerTlsIdentityCandidate& candidate,const ManagerTlsRegistration& r,const SecretBuffer<32>& protection,Confirm confirm,Virgin virgin,Guard guard,Rng rng){
		if(uncertain_){ return OwnerLogWrite::Uncertain; }
		if(!valid(r,device_) || !matches(candidate,r)){ return OwnerLogWrite::Denied; }
		auto permit=[&](){ return guard() && virgin() && confirm(r) && guard(); };
		if(!permit()){ return OwnerLogWrite::Denied; }
		Plain plain; Image image;
		if(!encode(plain,candidate,r) || !sealVaultData(image,binding(r),protection,plain,aead_,rng)){ return OwnerLogWrite::Failed; }
		plain.clear(); const auto result=log_.append(nullptr,image.bytes,permit);
		if(result==OwnerLogWrite::Uncertain){ uncertain_=true; } return result;
	}
	// 復元は空の候補だけを対象とし、独立登録記録と暗号化画像の双方を検証する。TLS開始は別途Gateで行う。
	template<class Confirm,class Guard> bool restore(ManagerTlsIdentityCandidate& candidate,const ManagerTlsRegistration& r,const SecretBuffer<32>& protection,Confirm confirm,Guard guard,mbedtls_f_rng_t* rng,void* ctx){
		if(uncertain_ || candidate.ready_ || candidate.device_!=device_ || !valid(r,device_) || !guard() || !confirm(r)){ return false; }
		Image image; Plain plain;
		if(log_.load(image.bytes)!=OwnerLogState::Ready || !openVaultData(plain,binding(r),protection,image.bytes.data(),image.bytes.size(),aead_) || !guard() || !confirm(r) || !decode(candidate,plain,r,rng,ctx)){ return false; }
		if(!guard() || !confirm(r) || !guard()){ return candidate.fail(); } return true;
	}
};
}
