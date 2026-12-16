#pragma once
#include <mbedtls/ssl.h>
#include <mbedtls/platform_time.h>
#include <mbedtls/pk.h>
#include <mbedtls/x509_crt.h>
#include <mbedtls/sha256.h>
#include <array>
#include <cstdint>
#include <cstddef>
namespace keycore {
enum class ManagerTlsResult : std::uint8_t { Pending, Ready, Closed, Failed };
// 個体証明書と秘密鍵は信頼済み内部処理が設定し、本オブジェクトより長寿命とする。
// TLS成立はクライアントの証明書信頼や所有者認証を証明しない。VerifiedHttpsの発行は別の信頼境界で行う。
// BIOは非ブロッキングの単一実行文脈専用。切断時の実TCPと暗号文キューの破棄は呼出し側が担当する。
class ManagerTlsMbedTls {
	mbedtls_ssl_config config_;
	mbedtls_ssl_context ssl_;
	enum class State : std::uint8_t { Idle, Handshake, Open, Closing } state_=State::Idle;
	const std::uint8_t* pendingWrite_=nullptr;
	std::size_t pendingSize_=0;
	bool paired_=false;
#if defined(MBEDTLS_HAVE_TIME_DATE) && defined(MBEDTLS_SSL_KEEP_PEER_CERTIFICATE)
	// ssl_configが参照する既存の証明書と専用CA。寿命はcloseまで。
	const mbedtls_x509_crt *own_=nullptr,*authority_=nullptr;
#endif
#if defined(MBEDTLS_HAVE_TIME_DATE)
	static bool dates(const mbedtls_x509_crt* chain){
		if(!chain){ return false; }
		for(auto p=chain;p;p=p->next){
			if(!p->raw.len || mbedtls_x509_time_is_future(&p->valid_from) || mbedtls_x509_time_is_past(&p->valid_to)){ return false; }
		}
		return true;
	}
#endif
	static bool pending(int result){ return result==MBEDTLS_ERR_SSL_WANT_READ || result==MBEDTLS_ERR_SSL_WANT_WRITE; }
	ManagerTlsResult fail(){ close(); return ManagerTlsResult::Failed; }
public:
	ManagerTlsMbedTls(){ mbedtls_ssl_config_init(&config_); mbedtls_ssl_init(&ssl_); }
	ManagerTlsMbedTls(const ManagerTlsMbedTls&)=delete;
	ManagerTlsMbedTls& operator=(const ManagerTlsMbedTls&)=delete;
	~ManagerTlsMbedTls(){ close(); }
	void close(){ mbedtls_ssl_free(&ssl_); mbedtls_ssl_config_free(&config_); mbedtls_ssl_init(&ssl_); mbedtls_ssl_config_init(&config_); state_=State::Idle; pendingWrite_=nullptr; pendingSize_=0; paired_=false;
#if defined(MBEDTLS_HAVE_TIME_DATE) && defined(MBEDTLS_SSL_KEEP_PEER_CERTIFICATE)
		own_=authority_=nullptr;
#endif
	}
	bool established() const{ return state_==State::Open; }
	// 共通鍵や匿名暗号への切替を行わず、固定TLS 1.2 ECDHE-ECDSA構成だけを使用する。
	bool start(mbedtls_x509_crt& cert,mbedtls_pk_context& key,mbedtls_f_rng_t* rng,void* rngCtx,void* bio,mbedtls_ssl_send_t* send,mbedtls_ssl_recv_t* recv){
		return startImpl(cert,key,nullptr,rng,rngCtx,bio,send,recv);
	}
	// 証明書検証と同じ時刻源。未構成や取得失敗をUTCの証拠にしない。
	static std::uint64_t verificationUtc(){
#if defined(MBEDTLS_HAVE_TIME_DATE)
		const auto t=mbedtls_time(nullptr);
		return t<=0 || t==static_cast<mbedtls_time_t>(-1)?0:static_cast<std::uint64_t>(t);
#else
		return 0;
#endif
	}
	// Secure用。証明書の日付検証は必要条件であり、時計・登録の真正性は別に検証する。
	static bool certificateCurrent(const mbedtls_x509_crt* chain){
#if defined(MBEDTLS_HAVE_TIME_DATE)
		return verificationUtc() && dates(chain);
#else
		(void)chain; return false;
#endif
	}
	// 信頼済み時刻と専用CAが成立する場合だけ相互TLSを開始する。
	bool startPaired(mbedtls_x509_crt& cert,mbedtls_pk_context& key,mbedtls_x509_crt& clientCa,bool trustedTime,mbedtls_f_rng_t* rng,void* rngCtx,void* bio,mbedtls_ssl_send_t* send,mbedtls_ssl_recv_t* recv){
#if defined(MBEDTLS_HAVE_TIME_DATE) && defined(MBEDTLS_SSL_KEEP_PEER_CERTIFICATE)
		if(!trustedTime || !verificationUtc() || !dates(&cert) || !dates(&clientCa) || !mbedtls_x509_crt_get_ca_istrue(&clientCa)){ return false; }
		if(!startImpl(cert,key,&clientCa,rng,rngCtx,bio,send,recv)){ return false; }
		own_=&cert; authority_=&clientCa; return true;
#else
		(void)cert; (void)key; (void)clientCa; (void)trustedTime; (void)rng; (void)rngCtx; (void)bio; (void)send; (void)recv; return false;
#endif
	}
	// ハンドシェイク時に有効でも、個別要求の受信・送信時に失効済みなら配送しない。
	bool pairedCurrent() const{
#if defined(MBEDTLS_HAVE_TIME_DATE) && defined(MBEDTLS_SSL_KEEP_PEER_CERTIFICATE)
		return paired_ && established() && verificationUtc() && mbedtls_ssl_get_verify_result(&ssl_)==0 &&
			dates(own_) && dates(authority_) && dates(mbedtls_ssl_get_peer_cert(&ssl_));
#else
		return false;
#endif
	}
	// 検証済み証明書の指紋のみを返す。登録・解除・用途別認可は別の境界で検査する。
	bool clientFingerprint(std::array<std::uint8_t,32>& out) const{
		out.fill(0);
#if defined(MBEDTLS_SSL_KEEP_PEER_CERTIFICATE)
		if(!pairedCurrent()){ return false; }
		const auto* peer=mbedtls_ssl_get_peer_cert(&ssl_);
		if(peer && peer->raw.len && mbedtls_sha256(peer->raw.p,peer->raw.len,out.data(),0)==0){ return true; }
		out.fill(0);
#endif
		return false;
	}
private:
	bool startImpl(mbedtls_x509_crt& cert,mbedtls_pk_context& key,mbedtls_x509_crt* clientCa,mbedtls_f_rng_t* rng,void* rngCtx,void* bio,mbedtls_ssl_send_t* send,mbedtls_ssl_recv_t* recv){
		if(state_!=State::Idle){ return false; }
		if(!cert.raw.len || !rng || !bio || !send || !recv || !mbedtls_pk_can_do(&cert.pk,MBEDTLS_PK_ECDSA) || !mbedtls_pk_can_do(&key,MBEDTLS_PK_ECDSA) || mbedtls_pk_check_pair(&cert.pk,&key,rng,rngCtx)!=0){ return false; }
		static const int suites[]={MBEDTLS_TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256,0};
		static const std::uint16_t groups[]={MBEDTLS_SSL_IANA_TLS_GROUP_SECP256R1,0};
		if(mbedtls_ssl_config_defaults(&config_,MBEDTLS_SSL_IS_SERVER,MBEDTLS_SSL_TRANSPORT_STREAM,MBEDTLS_SSL_PRESET_DEFAULT)!=0){ close(); return false; }
		mbedtls_ssl_conf_min_tls_version(&config_,MBEDTLS_SSL_VERSION_TLS1_2); mbedtls_ssl_conf_max_tls_version(&config_,MBEDTLS_SSL_VERSION_TLS1_2);
		mbedtls_ssl_conf_ciphersuites(&config_,suites); mbedtls_ssl_conf_groups(&config_,groups);
		mbedtls_ssl_conf_authmode(&config_,clientCa?MBEDTLS_SSL_VERIFY_REQUIRED:MBEDTLS_SSL_VERIFY_NONE);
		if(clientCa){ mbedtls_ssl_conf_ca_chain(&config_,clientCa,nullptr); }
		mbedtls_ssl_conf_rng(&config_,rng,rngCtx);
#if defined(MBEDTLS_SSL_RENEGOTIATION)
		mbedtls_ssl_conf_renegotiation(&config_,MBEDTLS_SSL_RENEGOTIATION_DISABLED);
#endif
		if(mbedtls_ssl_conf_own_cert(&config_,&cert,&key)!=0 || mbedtls_ssl_setup(&ssl_,&config_)!=0){ close(); return false; }
		mbedtls_ssl_set_bio(&ssl_,bio,send,recv,nullptr); paired_=clientCa!=nullptr; state_=State::Handshake; return true;
	}
public:
	// 一度に1ステップだけ進める。期限とUSB世代は外側で検査する。
	ManagerTlsResult handshake(){
		using R=ManagerTlsResult;
		if(state_!=State::Handshake){ return fail(); }
		const int result=mbedtls_ssl_handshake_step(&ssl_);
		if(pending(result)){ return R::Pending; }
		if(result!=0){ return fail(); }
		if(!mbedtls_ssl_is_handshake_over(&ssl_)){ return R::Pending; }
		if(mbedtls_ssl_get_version_number(&ssl_)!=MBEDTLS_SSL_VERSION_TLS1_2 || mbedtls_ssl_get_ciphersuite_id_from_ssl(&ssl_)!=MBEDTLS_TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256){ return fail(); }
		state_=State::Open;
		if(paired_){ std::array<std::uint8_t,32> fingerprint{}; if(!clientFingerprint(fingerprint)){ return fail(); } }
		return R::Ready;
	}
	ManagerTlsResult read(std::uint8_t* data,std::size_t capacity,std::size_t& count){
		using R=ManagerTlsResult; count=0;
		if(state_!=State::Open || (paired_ && !pairedCurrent()) || pendingWrite_ || !data || !capacity || capacity>16384){ return fail(); }
		const int result=mbedtls_ssl_read(&ssl_,data,capacity);
		if(pending(result)){ return R::Pending; }
		if(result==MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY){ close(); return R::Closed; }
		if(result<=0 || static_cast<std::size_t>(result)>capacity){ return fail(); }
		count=static_cast<std::size_t>(result); return R::Ready;
	}
	// WANT時は同一ポインタ・長さ・内容を維持し、再試行以外の操作を行わない。
	ManagerTlsResult write(const std::uint8_t* data,std::size_t size,std::size_t& count){
		using R=ManagerTlsResult; count=0;
		if(state_!=State::Open || (paired_ && !pairedCurrent()) || !data || !size || size>16384 || (pendingWrite_ && (pendingWrite_!=data || pendingSize_!=size))){ return fail(); }
		const int result=mbedtls_ssl_write(&ssl_,data,size);
		if(pending(result)){ pendingWrite_=data; pendingSize_=size; return R::Pending; }
		pendingWrite_=nullptr; pendingSize_=0;
		if(result<=0 || static_cast<std::size_t>(result)>size){ return fail(); }
		count=static_cast<std::size_t>(result); return R::Ready;
	}
	ManagerTlsResult shutdown(){
		using R=ManagerTlsResult;
		if((state_!=State::Open && state_!=State::Closing) || pendingWrite_){ return fail(); }
		state_=State::Closing; const int result=mbedtls_ssl_close_notify(&ssl_);
		if(pending(result)){ return R::Pending; }
		if(result!=0){ return fail(); }
		close(); return R::Closed;
	}
};
}
