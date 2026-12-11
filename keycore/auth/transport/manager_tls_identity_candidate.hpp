#pragma once
#include "manager_tls_identity.hpp"
#include <mbedtls/ecp.h>
#include <mbedtls/oid.h>
#include <cstdio>
#include <cstring>
#include <algorithm>
namespace keycore {
// 個体鍵と自己署名サーバー証明書のRAM候補。生成だけでは信頼登録も永続化も成立しない。
// 生成には外側の明示許可・信頼済み乱数・有効期間方針を要求する。TLSとGateより長寿命にする。
template<std::size_t Page,class Backend,class Auth,class Anchor,class Aead> class ManagerTlsIdentityStore;
template<class Store,class Provisioning> class ManagerLwipStoredIdentity;
class ManagerTlsIdentityCandidate {
	template<std::size_t,class,class,class,class> friend class ManagerTlsIdentityStore;
	template<class,class> friend class ManagerLwipStoredIdentity;
	const std::uint64_t device_;
	mbedtls_pk_context key_;
	mbedtls_x509_crt cert_;
	bool ready_=false;
	struct Writer { mbedtls_x509write_cert value; Writer(){ mbedtls_x509write_crt_init(&value); } ~Writer(){ mbedtls_x509write_crt_free(&value); } };
	void clear(){ mbedtls_x509_crt_free(&cert_); mbedtls_pk_free(&key_); mbedtls_x509_crt_init(&cert_); mbedtls_pk_init(&key_); ready_=false; }
	bool fail(){ clear(); return false; }
	static bool date(const char* p){ if(!p){ return false; } for(std::size_t i=0;i<14;++i){ if(p[i]<'0' || p[i]>'9'){ return false; } } return !p[14]; }
public:
	explicit ManagerTlsIdentityCandidate(std::uint64_t device):device_(device){ mbedtls_pk_init(&key_); mbedtls_x509_crt_init(&cert_); }
	ManagerTlsIdentityCandidate(const ManagerTlsIdentityCandidate&)=delete;
	ManagerTlsIdentityCandidate& operator=(const ManagerTlsIdentityCandidate&)=delete;
	~ManagerTlsIdentityCandidate(){ mbedtls_x509_crt_free(&cert_); mbedtls_pk_free(&key_); }
	// 一度生成した候補を差し替えない。公開証明書と秘密鍵は破棄まで不変とする。
	bool generateIpv4(const std::array<std::uint8_t,4>& ip,const char* notBefore,const char* notAfter,bool permitted,mbedtls_f_rng_t* rng,void* rngCtx){
		if(ready_ || !device_ || !permitted || !rng || !ip[0] || ip[0]>=224 || !date(notBefore) || !date(notAfter) || std::strcmp(notBefore,notAfter)>=0){ return false; }
		if(mbedtls_pk_setup(&key_,mbedtls_pk_info_from_type(MBEDTLS_PK_ECKEY))!=0 || mbedtls_ecp_gen_key(MBEDTLS_ECP_DP_SECP256R1,mbedtls_pk_ec(key_),rng,rngCtx)!=0){ return fail(); }
		Writer writer; auto* w=&writer.value; mbedtls_x509write_crt_set_version(w,MBEDTLS_X509_CRT_VERSION_3); mbedtls_x509write_crt_set_md_alg(w,MBEDTLS_MD_SHA256);
		mbedtls_x509write_crt_set_subject_key(w,&key_); mbedtls_x509write_crt_set_issuer_key(w,&key_);
		char subject[32]{}; const int n=std::snprintf(subject,sizeof(subject),"CN=KeyCore-%016llx",static_cast<unsigned long long>(device_));
		std::array<unsigned char,16> serial{}; if(n<=0 || static_cast<std::size_t>(n)>=sizeof(subject) || rng(rngCtx,serial.data(),serial.size())!=0 || std::all_of(serial.begin(),serial.end(),[](unsigned char b){ return !b; })){ return fail(); }
		// RFC 5280の正のシリアル番号。先頭の0を避け、残りの乱数を維持する。
		serial[0]=static_cast<unsigned char>((serial[0]&0x3f)|0x40);
		auto address=ip; mbedtls_x509_san_list san{}; san.node.type=MBEDTLS_X509_SAN_IP_ADDRESS; san.node.san.unstructured_name.p=address.data(); san.node.san.unstructured_name.len=address.size();
		unsigned char serverAuth[]=MBEDTLS_OID_SERVER_AUTH; mbedtls_asn1_sequence eku{}; eku.buf.tag=MBEDTLS_ASN1_OID; eku.buf.p=serverAuth; eku.buf.len=sizeof(serverAuth)-1;
		if(mbedtls_x509write_crt_set_subject_name(w,subject)!=0 || mbedtls_x509write_crt_set_issuer_name(w,subject)!=0 || mbedtls_x509write_crt_set_serial_raw(w,serial.data(),serial.size())!=0 || mbedtls_x509write_crt_set_validity(w,notBefore,notAfter)!=0 || mbedtls_x509write_crt_set_basic_constraints(w,0,-1)!=0 || mbedtls_x509write_crt_set_key_usage(w,MBEDTLS_X509_KU_DIGITAL_SIGNATURE)!=0 || mbedtls_x509write_crt_set_ext_key_usage(w,&eku)!=0 || mbedtls_x509write_crt_set_subject_alternative_name(w,&san)!=0){ return fail(); }
		std::array<unsigned char,1024> der{}; const int size=mbedtls_x509write_crt_der(w,der.data(),der.size(),rng,rngCtx);
		if(size<=0 || static_cast<std::size_t>(size)>der.size() || mbedtls_x509_crt_parse_der(&cert_,der.data()+der.size()-size,static_cast<std::size_t>(size))!=0 || mbedtls_pk_check_pair(&cert_.pk,&key_,rng,rngCtx)!=0){ return fail(); }
		ready_=true; return true;
	}
	const mbedtls_x509_crt* publicCertificate() const{ if(!ready_){ return nullptr; } return &cert_; }
	bool fingerprint(ManagerCertificateFingerprint& out) const{ out.fill(0); return ready_ && managerCertificateFingerprint(cert_,out); }
	// 独立確認を経た登録記録だけをGateへ渡す。秘密鍵の取得APIは提供しない。
	bool activate(ManagerTlsIdentityGate& gate,const ManagerTlsRegistration& record,bool confirmed,mbedtls_f_rng_t* rng,void* rngCtx){ return ready_ && record.device==device_ && gate.activate(record,confirmed,cert_,key_,rng,rngCtx); }
};
}
