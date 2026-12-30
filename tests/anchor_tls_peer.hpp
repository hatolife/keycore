#pragma once
#include "anchor_sqlite_store.hpp"
#include "../keycore/auth/transport/anchor_tls.hpp"
#include <mbedtls/entropy.h>
#include <mbedtls/ctr_drbg.h>
#include <openssl/rand.h>
#include <openssl/ssl.h>
#include <chrono>
#include <csignal>
#include <sys/socket.h>

namespace {
using Byte=std::uint8_t;
using Clock=std::chrono::steady_clock;
using Step=AnchorStep;
enum class Fault {
	None, NoClient, NoKey, OtherClient, ForeignClient, ServerPin, ServerName, WrongScope, WrongSession, RequestNumber,
	WrongChallenge, WrongEcho, WrongPermit, Short, Extra, Random, ServerRevoked, Lost, ChangedReceipt, Expired, OwnDate, AuthorityDate
};
struct Lease {
	const AnchorScope binding;
	explicit Lease(const AnchorScope& s=scope):binding(s){}
	Clock::time_point end=Clock::now()+std::chrono::seconds(6);
	int* expiry=nullptr;
	bool active=true;
	bool operator()(const AnchorScope& s,const AnchorPeer&) const{ return active && s==binding && Clock::now()<end; }
};
AnchorPeer fingerprint(const char* path){
	auto* in=std::fopen(path,"r");
	CHECK(in);
	auto* cert=PEM_read_X509(in,nullptr,nullptr,nullptr);
	CHECK(!std::fclose(in) && cert);
	unsigned size=0;
	AnchorPeer hash;
	CHECK(X509_digest(cert,EVP_sha256(),hash.data(),&size)==1 && size==hash.size());
	X509_free(cert);
	return hash;
}
// OpenSSL側は登録済みクライアントだけに権限を付与する。外部ポートを開かない。
struct Server {
	SSL_CTX* config=nullptr;
	SSL* ssl=nullptr;
	const Fault fault;
	const AnchorScope binding;
	Clock::time_point end=Clock::now()+std::chrono::seconds(6);
	bool ready=false;
	explicit Server(int fd,Fault f,const AnchorScope& s=scope):fault(f),binding(s){
		config=SSL_CTX_new(TLS_server_method());
		CHECK(config && SSL_CTX_set_min_proto_version(config,TLS1_2_VERSION) &&
			SSL_CTX_set_max_proto_version(config,TLS1_2_VERSION) &&
			SSL_CTX_set_cipher_list(config,"ECDHE-ECDSA-AES128-GCM-SHA256"));
		SSL_CTX_set_options(config,SSL_OP_NO_TICKET|SSL_OP_NO_RENEGOTIATION);
		SSL_CTX_set_session_cache_mode(config,SSL_SESS_CACHE_OFF);
		SSL_CTX_set_verify(config,SSL_VERIFY_PEER|SSL_VERIFY_FAIL_IF_NO_PEER_CERT,nullptr);
		CHECK(SSL_CTX_load_verify_locations(config,"ca.crt",nullptr)==1);
		CHECK(SSL_CTX_use_certificate_file(config,"server.crt",SSL_FILETYPE_PEM)==1);
		CHECK(SSL_CTX_use_PrivateKey_file(config,"server.key",SSL_FILETYPE_PEM)==1);
		ssl=SSL_new(config);
		CHECK(ssl && SSL_set_fd(ssl,fd)==1);
		if(SSL_accept(ssl)!=1 || SSL_get_verify_result(ssl)!=X509_V_OK || SSL_session_reused(ssl)){ return; }
		auto* peer=SSL_get0_peer_certificate(ssl);
		unsigned n=0;
		AnchorPeer hash{};
		ready=peer && X509_digest(peer,EVP_sha256(),hash.data(),&n)==1 &&
			n==hash.size() && hash==fingerprint("registered.crt");
	}
	~Server(){ SSL_free(ssl); SSL_CTX_free(config); }
	bool current(const AnchorScope& s) const{ return ready && s==binding && Clock::now()<end; }
	bool send(AnchorFrame frame){
		const auto code=static_cast<Step>(frame[5]);
		if(code==Step::Challenge && fault==Fault::WrongEcho){ frame[108]^=1; }
		if(code==Step::Receipt && frame[6]==2 && fault==Fault::ChangedReceipt){ frame[164]^=1; }
		const auto n=code==Step::Challenge && fault==Fault::Short?199u:200u;
		if(code==Step::Challenge && fault==Fault::Extra){
			std::array<Byte,201> extra{};
			std::copy(frame.begin(),frame.end(),extra.begin());
			return SSL_write(ssl,extra.data(),extra.size())==201;
		}
		// 有効なTLSレコードが複数に分割されても全200 Bを1件として扱う。
		for(unsigned pos=0;pos<n;){
			const auto chunk=std::min(29u,n-pos);
			if(SSL_write(ssl,frame.data()+pos,chunk)!=static_cast<int>(chunk)){ return false; }
			pos+=chunk;
		}
		return n==200;
	}
	bool receive(AnchorFrame& frame){
		std::size_t pos=0;
		while(pos<frame.size()){
			const int got=SSL_read(ssl,frame.data()+pos,static_cast<int>(std::min<std::size_t>(frame.size()-pos,13)));
			if(got<=0){ return false; }
			pos+=got;
		}
		if(SSL_pending(ssl)){ return false; }
		const auto code=static_cast<Step>(frame[5]);
		if(code==Step::Request && frame[6]==2){
			if(fault==Fault::WrongSession){ frame[48]^=1; }
			if(fault==Fault::RequestNumber){ frame[64]=1; }
			if(fault==Fault::WrongScope){ frame[7]=static_cast<Byte>(AnchorPurpose::Owner); }
		}
		if(code==Step::Permit){
			if(fault==Fault::WrongChallenge){ frame[140]^=1; }
			if(fault==Fault::WrongPermit){ frame[108]^=1; }
			if(fault==Fault::ServerRevoked){ ready=false; }
		}
		return true;
	}
};

struct FileIdentity {
	bool operator()(const std::string& name,mbedtls_pk_context& key,mbedtls_ctr_drbg_context& rng) const{
		return !mbedtls_pk_parse_keyfile(&key,(name+".key").c_str(),nullptr,mbedtls_ctr_drbg_random,&rng);
	}
};
struct Client {
	int fd;
	mbedtls_entropy_context entropy;
	mbedtls_ctr_drbg_context rng;
	mbedtls_ssl_config config;
	mbedtls_ssl_context ssl;
	mbedtls_x509_crt ca,certificate;
	mbedtls_pk_context key;
	bool ready=false;
	static int send(void* ctx,const Byte* data,std::size_t n){
		return static_cast<int>(::send(*static_cast<int*>(ctx),data,std::min<std::size_t>(83,n),MSG_NOSIGNAL));
	}
	static int receive(void* ctx,Byte* data,std::size_t n){
		return static_cast<int>(::recv(*static_cast<int*>(ctx),data,std::min<std::size_t>(71,n),0));
	}
	template<class Loader> Client(int socket,Fault fault,Loader& select):fd(socket){
		mbedtls_entropy_init(&entropy); mbedtls_ctr_drbg_init(&rng);
		mbedtls_ssl_config_init(&config); mbedtls_ssl_init(&ssl);
		mbedtls_x509_crt_init(&ca); mbedtls_x509_crt_init(&certificate); mbedtls_pk_init(&key);
		CHECK(!mbedtls_ctr_drbg_seed(&rng,mbedtls_entropy_func,&entropy,nullptr,0));
		CHECK(!mbedtls_x509_crt_parse_file(&ca,"ca.crt"));
		CHECK(!mbedtls_ssl_config_defaults(&config,MBEDTLS_SSL_IS_CLIENT,MBEDTLS_SSL_TRANSPORT_STREAM,MBEDTLS_SSL_PRESET_DEFAULT));
		mbedtls_ssl_conf_min_tls_version(&config,MBEDTLS_SSL_VERSION_TLS1_2);
		mbedtls_ssl_conf_max_tls_version(&config,MBEDTLS_SSL_VERSION_TLS1_2);
		static const int suites[]={MBEDTLS_TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256,0};
		mbedtls_ssl_conf_ciphersuites(&config,suites);
		mbedtls_ssl_conf_authmode(&config,MBEDTLS_SSL_VERIFY_REQUIRED);
		mbedtls_ssl_conf_ca_chain(&config,&ca,nullptr);
		mbedtls_ssl_conf_rng(&config,mbedtls_ctr_drbg_random,&rng);
		mbedtls_ssl_conf_session_tickets(&config,MBEDTLS_SSL_SESSION_TICKETS_DISABLED);
		if(fault!=Fault::NoClient){
			const std::string name=fault==Fault::OtherClient?"unknown":fault==Fault::ForeignClient?"foreign":"registered";
			CHECK(!mbedtls_x509_crt_parse_file(&certificate,(name+".crt").c_str()));
			if(!select(name,key,rng)){ return; }
			CHECK(!mbedtls_pk_check_pair(&certificate.pk,&key,mbedtls_ctr_drbg_random,&rng));
			CHECK(!mbedtls_ssl_conf_own_cert(&config,&certificate,&key));
		}
		CHECK(!mbedtls_ssl_setup(&ssl,&config));
		CHECK(!mbedtls_ssl_set_hostname(&ssl,fault==Fault::ServerName?"wrong.test":"keycore.test"));
		mbedtls_ssl_set_bio(&ssl,&fd,send,receive,nullptr);
		ready=!mbedtls_ssl_handshake(&ssl);
	}
	~Client(){
		mbedtls_ssl_free(&ssl); mbedtls_ssl_config_free(&config);
		mbedtls_pk_free(&key); mbedtls_x509_crt_free(&certificate); mbedtls_x509_crt_free(&ca);
		mbedtls_ctr_drbg_free(&rng); mbedtls_entropy_free(&entropy);
	}
};
}
