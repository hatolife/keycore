#pragma once
#include "manager_tls_identity.hpp"
namespace keycore {
// lwIP接続開始を個体信頼Gateに拘束する。信頼登録と鍵の寿命は上位層が所有する。
class ManagerLwipIdentityService {
	ManagerTlsIdentityGate& gate_;
	mbedtls_f_rng_t* const rng_;
	void* const context_;
public:
	ManagerLwipIdentityService(ManagerTlsIdentityGate& gate,mbedtls_f_rng_t* rng,void* context):gate_(gate),rng_(rng),context_(context){}
	std::uint32_t trustGeneration() const{ return rng_?gate_.trustGeneration():0; }
	template<class Bio> bool startTls(ManagerTlsMbedTls& tls,Bio& bio,std::uint32_t generation){ return generation && generation==trustGeneration() && gate_.start(tls,generation,rng_,context_,&bio,Bio::send,Bio::recv); }
};
}
