#pragma once
#include "credential_verification.hpp"
#include "device_keys.hpp"

namespace keycore { namespace rp2350 {
using CredentialId=std::array<std::uint8_t,160>;
// 0132。端末IDとオブジェクト番号を外部へ送らない。台帳にID全体のハッシュを記録する。
// 利用者IDは個体・用途・オブジェクト・世代専用の鍵で保護する。平文の取出し口を設けない。
class DeviceKeys::CredentialIssuer {
	template<class,class,class,class,class> friend class CredentialAuthority;
	DeviceKeys& keys_;
	explicit CredentialIssuer(DeviceKeys& keys):keys_(keys){}
	bool bound(const CtapOperation& op) const{
		return keys_.state_==State::Ready && keys_.identity_.device==op.device &&
			keys_.identity_.key==op.key && keys_.identity_.generation==op.generation;
	}
	template<class Rng> bool issue(const CtapOperation& op,const CredentialCommand& cmd,ElementKey& key,
			Rng& rng,CredentialId& out){
		out={};
		key.credential={};
		if(!bound(op) || !op.received(cmd) || !key.identity.valid() || key.identity.board!=op.device ||
			key.purpose!=ElementPurpose::FidoEs256 || !key.requireUv || key.generation!=op.generation ||
			key.rp!=cmd.rp() || !key.object || !cmd.userSize() || cmd.userSize()>64){ return false; }
		constexpr std::size_t N=4+64+32+32;
		SecretBuffer<N> plain,check;
		auto* p=plain.data();
		p[0]=1; p[1]=3; p[2]=static_cast<Byte>(cmd.userSize());
		std::copy_n(cmd.user(),cmd.userSize(),p+4);
		std::copy(cmd.rp().begin(),cmd.rp().end(),p+68);
		const VaultDataBinding binding{op.device,key.object,op.generation};
		VaultDataImage<N> image;
		constexpr auto skip=vault_data_detail::HeaderSize;
		static_assert(CredentialId{}.size()+skip==VaultDataImage<N>{}.bytes.size(),"opaque identifier size");
		ElementHash hash{};
		if(!rng(p+100,32) || !vault_data_detail::nonzero(p+100,32) || !bound(op) ||
			!keys_.seal(image,binding,plain,Use::Credential,rng) ||
			!keys_.open(check,binding,image,Use::Credential) || mbedtls_ct_memcmp(p,check.data(),N) ||
			mbedtls_sha256(image.bytes.data()+skip,out.size(),hash.data(),0) || hash==ElementHash{} || !bound(op)){
			return false;
		}
		std::copy_n(image.bytes.data()+skip,out.size(),out.begin());
		key.credential=hash;
		return true;
	}
};
}}
