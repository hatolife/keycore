#pragma once
#include "manager_tls_mbedtls.hpp"
#include <mbedtls/sha256.h>
#include <array>
namespace keycore {
using ManagerCertificateFingerprint=std::array<std::uint8_t,32>;
// 公開証明書のDER全体を照合する。TLS秘密鍵の指紋やBoard IDを信頼登録の代替にしない。
inline bool managerCertificateFingerprint(const mbedtls_x509_crt& cert,ManagerCertificateFingerprint& out){
	out.fill(0);
	if(!cert.raw.p || !cert.raw.len || mbedtls_sha256(cert.raw.p,cert.raw.len,out.data(),0)!=0){ out.fill(0); return false; }
	return true;
}
// 独立した信頼済み登録経路の記録。revisionは新規承認ごとに増加し、永続的な真正性と巻戻し拒否は登録元の責務。
struct ManagerTlsRegistration { std::uint64_t device=0; std::uint32_t revision=0; ManagerCertificateFingerprint fingerprint{}; };
// 個体証明書と鍵を実際に照合してから信頼世代を発行する。ブラウザの証明書検証を証明するものではない。
// cert/keyは登録世代の間不変で外側が所有し、変更前にrevokeを呼び、既存TLSを停止する。
class ManagerTlsIdentityGate {
	const std::uint64_t device_;
	std::uint32_t latest_=0,active_=0;
	ManagerCertificateFingerprint fingerprint_{};
	mbedtls_x509_crt* cert_=nullptr;
	mbedtls_pk_context* key_=nullptr;
public:
	explicit ManagerTlsIdentityGate(std::uint64_t device):device_(device){}
	ManagerTlsIdentityGate(const ManagerTlsIdentityGate&)=delete;
	ManagerTlsIdentityGate& operator=(const ManagerTlsIdentityGate&)=delete;
	std::uint32_t trustGeneration() const{ return active_; }
	void revoke(){ active_=0; fingerprint_.fill(0); cert_=nullptr; key_=nullptr; }
	// confirmedは別経路の個体指紋・登録の確認を表す内部証拠。HTTP/TLSの入力値を直接渡さない。
	bool activate(const ManagerTlsRegistration& registration,bool confirmed,mbedtls_x509_crt& cert,mbedtls_pk_context& key,mbedtls_f_rng_t* rng,void* rngCtx){
		revoke();
		ManagerCertificateFingerprint actual{};
		if(!confirmed || !device_ || registration.device!=device_ || registration.revision<=latest_ || !rng || !managerCertificateFingerprint(cert,actual) || actual!=registration.fingerprint || !mbedtls_pk_can_do(&cert.pk,MBEDTLS_PK_ECDSA) || !mbedtls_pk_can_do(&key,MBEDTLS_PK_ECDSA) || mbedtls_pk_check_pair(&cert.pk,&key,rng,rngCtx)!=0){ return false; }
		latest_=active_=registration.revision; fingerprint_=actual; cert_=&cert; key_=&key; return true;
	}
private:
	bool startAllowed(std::uint32_t expected){
		if(!expected || expected!=active_ || !cert_ || !key_){ return false; }
		ManagerCertificateFingerprint actual{};
		if(!managerCertificateFingerprint(*cert_,actual) || actual!=fingerprint_){ revoke(); return false; }
		return true;
	}
public:
	// TLS開始時も登録証明書を照合する。旧世代で新接続を開始しない。
	bool start(ManagerTlsMbedTls& tls,std::uint32_t expected,mbedtls_f_rng_t* rng,void* rngCtx,void* bio,mbedtls_ssl_send_t* send,mbedtls_ssl_recv_t* recv){
		if(!startAllowed(expected)){ return false; }
		if(!tls.start(*cert_,*key_,rng,rngCtx,bio,send,recv)){ revoke(); return false; }
		return true;
	}
	// 相互TLSでも個体信頼世代を照合する。クライアントCA・時刻の真正性は外側で検査する。
	bool startPaired(ManagerTlsMbedTls& tls,std::uint32_t expected,mbedtls_x509_crt& clientCa,bool trustedTime,mbedtls_f_rng_t* rng,void* rngCtx,void* bio,mbedtls_ssl_send_t* send,mbedtls_ssl_recv_t* recv){
		if(!startAllowed(expected) || !trustedTime){ return false; }
		if(!tls.startPaired(*cert_,*key_,clientCa,trustedTime,rng,rngCtx,bio,send,recv)){ revoke(); return false; }
		return true;
	}
};
}
