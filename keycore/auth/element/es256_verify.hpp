#pragma once
#include "fido_element.hpp"
#include <mbedtls/ecdsa.h>

namespace keycore {
// 公開点と署名だけをMbed TLSで検証する。秘密鍵を受け取らない。
class ElementEs256Verifier {
	mbedtls_ecdsa_context context_;
	bool ready_=false;
	// P-256の正整数は符号用の0を含め最大33 B。DERの最短表現だけを受理する。
	static bool canonical(const ElementSignature& sig){
		const auto& d=sig.der;
		if(sig.size<8 || sig.size>d.size() || d[0]!=0x30 || d[1]!=sig.size-2){ return false; }
		std::size_t pos=2;
		for(unsigned part=0;part<2;++part){
			if(sig.size-pos<3 || d[pos++]!=2){ return false; }
			const auto length=d[pos++];
			if(!length || length>33 || length>sig.size-pos || (d[pos]&0x80) ||
				(!d[pos] && (length==1 || !(d[pos+1]&0x80))) || (length==33 && d[pos])){ return false; }
			pos+=length;
		}
		return pos==sig.size;
	}
public:
	ElementEs256Verifier(){ mbedtls_ecdsa_init(&context_); }
	ElementEs256Verifier(const ElementEs256Verifier&)=delete;
	ElementEs256Verifier& operator=(const ElementEs256Verifier&)=delete;
	~ElementEs256Verifier(){ mbedtls_ecdsa_free(&context_); }
	bool load(const ElementPoint& point){
		mbedtls_ecp_group group; mbedtls_ecp_group_init(&group);
		mbedtls_ecp_point q; mbedtls_ecp_point_init(&q);
		const auto id=MBEDTLS_ECP_DP_SECP256R1;
		const bool valid=point[0]==4 && !mbedtls_ecp_group_load(&group,id) &&
			!mbedtls_ecp_point_read_binary(&group,&q,point.data(),point.size()) &&
			!mbedtls_ecp_check_pubkey(&group,&q) && !mbedtls_ecp_set_public_key(id,&context_,&q);
		mbedtls_ecp_point_free(&q); mbedtls_ecp_group_free(&group);
		ready_=valid; return valid;
	}
	bool verify(const ElementHash& digest,const ElementSignature& sig){
		return ready_ && canonical(sig) &&
			mbedtls_ecdsa_read_signature(&context_,digest.data(),digest.size(),sig.der.data(),sig.size)==0;
	}
};
}
