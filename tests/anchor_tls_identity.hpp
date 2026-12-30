#pragma once
#include "anchor_tls_fixture.hpp"
#include "../keycore/platform/rp2350/device_keys.hpp"

namespace {
struct AnchorIdentity {
	using DeviceKeys=keycore::rp2350::DeviceKeys;
	DeviceKeys& keys;
	const AnchorScope binding;
	DeviceKeys::TlsImage sealed{};
	VaultDataBinding clientBinding() const{ return {binding.device,0x4b434154u,binding.generation}; }
	// 使い捨ての試験用証明書に対応する鍵を製造時にだけ取り込み、通常は個体鍵で復元する。
	template<class Rng> void prepare(Rng& nonce){
		mbedtls_pk_context identity;
		mbedtls_pk_init(&identity);
		auto fill=[](void*,Byte* p,std::size_t n){ return n<=1024 && RAND_bytes(p,static_cast<int>(n))==1?0:-1; };
		CHECK(!mbedtls_pk_parse_keyfile(&identity,"registered.key",nullptr,fill,nullptr));
		CHECK(mbedtls_pk_can_do(&identity,MBEDTLS_PK_ECKEY));
		SecretBuffer<32> scalar;
		std::size_t size=0;
		CHECK(!mbedtls_ecp_write_key_ext(mbedtls_pk_ec(identity),&size,scalar.data(),scalar.size()) && size==32);
		mbedtls_pk_free(&identity);
		CHECK(keys.protect(sealed,clientBinding(),scalar,nonce));
		scalar.clear();
		auto changed=sealed;
		changed.record.bytes.back()^=1;
		CHECK(!keys.recover(scalar,clientBinding(),changed));
		auto wrong=clientBinding(); ++wrong.generation;
		CHECK(!keys.recover(scalar,wrong,sealed));
	}
	bool operator()(const std::string& name,mbedtls_pk_context& key,mbedtls_ctr_drbg_context& rng) const{
		SecretBuffer<32> scalar;
		if(name!="registered" || !keys.recover(scalar,clientBinding(),sealed) ||
			mbedtls_pk_setup(&key,mbedtls_pk_info_from_type(MBEDTLS_PK_ECKEY))){ return false; }
		auto* ec=mbedtls_pk_ec(key);
		return !mbedtls_ecp_read_key(MBEDTLS_ECP_DP_SECP256R1,ec,scalar.data(),scalar.size()) &&
			!mbedtls_ecp_keypair_calc_public(ec,mbedtls_ctr_drbg_random,&rng);
	}
};
}
