#pragma once
#include "anchor_tls.hpp"

namespace keycore {
// 0131。登録した保存先への接続1本を所有する。Streamは期限のある同期通信だけに使用する。
// 証明書・鍵、専用の信頼元、名前、指紋、Leaseは保護側の信頼済み登録に由来する。
// Leaseは時刻の信頼、接続世代、用途と失効を通信の前後にも照合する。
template<class Lease,class Stream> class AnchorClient {
	using Byte=std::uint8_t;
	using Size=std::size_t;
	enum class State { New, Opening, Idle, Operating, Stopped };
	State state_=State::New;
	Lease& lease_;
	Stream& stream_;
	const AnchorScope scope_;
	const AnchorPeer peer_;
	mbedtls_x509_crt &cert_,&ca_;
	mbedtls_ssl_config config_;
	mbedtls_ssl_context ssl_;
	AnchorTls<Lease> tls_;
	AnchorChannel<AnchorTls<Lease>> channel_;

	bool stop(){ state_=State::Stopped; return false; }
	bool allowed(){
		const auto state=state_;
		return (state==State::Opening || state==State::Operating) && lease_(scope_,peer_) &&
			ManagerTlsMbedTls::certificateCurrent(&cert_) && ManagerTlsMbedTls::certificateCurrent(&ca_) &&
			state_==state;
	}
	static int send(void* self,const Byte* p,Size n){
		auto& c=*static_cast<AnchorClient*>(self);
		if(!p || !n || !c.allowed()){ return MBEDTLS_ERR_SSL_BAD_INPUT_DATA; }
		const auto sent=c.stream_.send(p,n);
		return sent>0 && static_cast<Size>(sent)<=n && c.allowed()?sent:MBEDTLS_ERR_SSL_BAD_INPUT_DATA;
	}
	static int receive(void* self,Byte* p,Size n){
		auto& c=*static_cast<AnchorClient*>(self);
		if(!p || !n || !c.allowed()){ return MBEDTLS_ERR_SSL_BAD_INPUT_DATA; }
		const auto got=c.stream_.receive(p,n);
		return got>0 && static_cast<Size>(got)<=n && c.allowed()?got:MBEDTLS_ERR_SSL_BAD_INPUT_DATA;
	}
	// クライアント証明書の送信前にも登録を確認し、通常の名前・チェーン検証の失敗を上書きしない。
	static int verify(void* self,mbedtls_x509_crt* cert,int depth,std::uint32_t* flags){
		auto& c=*static_cast<AnchorClient*>(self);
		AnchorPeer hash{};
		if(!cert || !flags || depth<0 || !c.allowed()){ return MBEDTLS_ERR_X509_FATAL_ERROR; }
		if(!depth && (!cert->raw.p || !cert->raw.len || mbedtls_sha256(cert->raw.p,cert->raw.len,hash.data(),0) ||
			hash!=c.peer_)){ *flags|=MBEDTLS_X509_BADCERT_NOT_TRUSTED; }
		return 0;
	}
	template<class Operation> bool exchange(Operation run,AnchorReceipt& out){
		out={};
		if(state_!=State::Idle){ return stop(); }
		state_=State::Operating;
		AnchorReceipt receipt;
		if(!allowed() || !run(receipt) || !tls_.current(scope_) || !allowed()){ return stop(); }
		state_=State::Idle; out=receipt;
		return true;
	}
public:
	AnchorClient(Lease& lease,Stream& stream,const AnchorScope& scope,const AnchorPeer& peer,
			mbedtls_x509_crt& cert,mbedtls_x509_crt& ca)
		:lease_(lease),stream_(stream),scope_(scope),peer_(peer),cert_(cert),ca_(ca),
		tls_(ssl_,lease_,scope_,peer_,cert_,ca_),channel_(tls_,scope_){
		mbedtls_ssl_init(&ssl_); mbedtls_ssl_config_init(&config_);
	}
	AnchorClient(const AnchorClient&)=delete;
	AnchorClient& operator=(const AnchorClient&)=delete;
	~AnchorClient(){ stop(); mbedtls_ssl_free(&ssl_); mbedtls_ssl_config_free(&config_); }
	bool stopped() const{ return state_==State::Stopped; }
	void revoke(){ stop(); }
	bool open(const char* name,mbedtls_pk_context& key,mbedtls_f_rng_t* random,void* rng){
		if(state_!=State::New){ return stop(); }
		state_=State::Opening;
		if(!name || !*name || !random || !scope_.valid() || peer_==AnchorPeer{} || !allowed() ||
			!mbedtls_x509_crt_get_ca_istrue(&ca_) || mbedtls_x509_crt_get_ca_istrue(&cert_) ||
			mbedtls_ssl_config_defaults(&config_,MBEDTLS_SSL_IS_CLIENT,MBEDTLS_SSL_TRANSPORT_STREAM,MBEDTLS_SSL_PRESET_DEFAULT)){
			return stop();
		}
		static const int suites[]={MBEDTLS_TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256,0};
		mbedtls_ssl_conf_min_tls_version(&config_,MBEDTLS_SSL_VERSION_TLS1_2);
		mbedtls_ssl_conf_max_tls_version(&config_,MBEDTLS_SSL_VERSION_TLS1_2);
		mbedtls_ssl_conf_ciphersuites(&config_,suites);
		mbedtls_ssl_conf_rng(&config_,random,rng);
		mbedtls_ssl_conf_authmode(&config_,MBEDTLS_SSL_VERIFY_REQUIRED);
		mbedtls_ssl_conf_ca_chain(&config_,&ca_,nullptr);
		mbedtls_ssl_conf_verify(&config_,verify,this);
#ifdef MBEDTLS_SSL_SESSION_TICKETS
		mbedtls_ssl_conf_session_tickets(&config_,MBEDTLS_SSL_SESSION_TICKETS_DISABLED);
#endif
#ifdef MBEDTLS_SSL_RENEGOTIATION
		mbedtls_ssl_conf_renegotiation(&config_,MBEDTLS_SSL_RENEGOTIATION_DISABLED);
#endif
		if(mbedtls_ssl_conf_own_cert(&config_,&cert_,&key) || mbedtls_ssl_setup(&ssl_,&config_) ||
			mbedtls_ssl_set_hostname(&ssl_,name)){ return stop(); }
		mbedtls_ssl_set_bio(&ssl_,this,send,receive,nullptr);
		for(unsigned i=0;i<64 && !mbedtls_ssl_is_handshake_over(&ssl_);++i){
			if(!allowed() || mbedtls_ssl_handshake_step(&ssl_)){ return stop(); }
		}
		if(!tls_.current(scope_) || !allowed()){ return stop(); }
		state_=State::Idle;
		return true;
	}
	bool current(){
		if(state_!=State::Idle){ return stop(); }
		state_=State::Operating;
		if(!allowed() || !tls_.current(scope_) || !allowed()){ return stop(); }
		state_=State::Idle;
		return true;
	}
	bool read(const AnchorRequest& r,AnchorReceipt& out){
		return exchange([&](AnchorReceipt& reply){ return channel_.read(r,reply); },out);
	}
	template<class Guard> bool replace(const AnchorRequest& r,Guard guard,AnchorReceipt& out){
		return exchange([&](AnchorReceipt& reply){ return channel_.replace(r,guard,reply); },out);
	}
};
}
