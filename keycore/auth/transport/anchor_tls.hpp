#pragma once
#include "../secret/anchor_channel.hpp"
#include "manager_tls_mbedtls.hpp"
#include <mbedtls/sha256.h>

namespace keycore {
using AnchorPeer=std::array<std::uint8_t,32>;
// 0092評価用。相互TLSの接続確立、名前・時刻・用途の検証は接続側が担当する。
// 同じ接続を専有し再交渉・再開しない。BIOは期限付きの同期I/Oに限定し、途中エラーを再送しない。
template<class Lease> class AnchorTls {
	mbedtls_ssl_context& ssl_;
	Lease& lease_;
	const AnchorScope scope_;
	const AnchorPeer peer_;
	const mbedtls_x509_crt &own_,&authority_;
	bool stopped_=false;
	bool stop(){ stopped_=true; return false; }
	bool verified(){
		if(stopped_ || !scope_.valid() || peer_==AnchorPeer{} || !mbedtls_ssl_is_handshake_over(&ssl_) ||
			mbedtls_ssl_get_verify_result(&ssl_) || mbedtls_ssl_get_version_number(&ssl_)!=MBEDTLS_SSL_VERSION_TLS1_2 ||
			mbedtls_ssl_get_ciphersuite_id_from_ssl(&ssl_)!=MBEDTLS_TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256){
			return stop();
		}
		const auto* cert=mbedtls_ssl_get_peer_cert(&ssl_);
		AnchorPeer digest{};
		if(!ManagerTlsMbedTls::certificateCurrent(&own_) || !ManagerTlsMbedTls::certificateCurrent(&authority_) ||
			!mbedtls_x509_crt_get_ca_istrue(&authority_) || !ManagerTlsMbedTls::certificateCurrent(cert) ||
			!cert->raw.p || !cert->raw.len ||
			mbedtls_sha256(cert->raw.p,cert->raw.len,digest.data(),0) || digest!=peer_){ return stop(); }
		if(!lease_(scope_,peer_)){ return stop(); }
		return !stopped_;
	}
public:
	AnchorTls(mbedtls_ssl_context& ssl,Lease& lease,const AnchorScope& scope,const AnchorPeer& peer,
			const mbedtls_x509_crt& own,const mbedtls_x509_crt& authority)
		:ssl_(ssl),lease_(lease),scope_(scope),peer_(peer),own_(own),authority_(authority){}
	AnchorTls(const AnchorTls&)=delete;
	AnchorTls& operator=(const AnchorTls&)=delete;
	bool current(const AnchorScope& expected){ return expected==scope_?verified():stop(); }
	bool send(const AnchorFrame& frame){
		std::size_t n=0;
		while(n<frame.size() && verified()){
			const int sent=mbedtls_ssl_write(&ssl_,frame.data()+n,frame.size()-n);
			if(sent<=0 || static_cast<std::size_t>(sent)>frame.size()-n){ return stop(); }
			n+=sent;
		}
		return n==frame.size() && verified();
	}
	bool receive(AnchorFrame& frame){
		frame={};
		AnchorFrame temp{};
		std::size_t n=0;
		while(n<temp.size() && verified()){
			const int got=mbedtls_ssl_read(&ssl_,temp.data()+n,temp.size()-n);
			if(got<=0 || static_cast<std::size_t>(got)>temp.size()-n){ return stop(); }
			n+=got;
		}
		if(n!=temp.size() || mbedtls_ssl_get_bytes_avail(&ssl_) || !verified()){ return stop(); }
		frame=temp;
		return true;
	}
};
}
