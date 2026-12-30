#pragma once
#include "vault_password.hpp"
#include "../../auth/secret/manager_vault_format.hpp"

namespace keycore { namespace rp2350 { namespace vault_owner {
// 0096。個体鍵で保護した照合値、2系統のラップと試行枠を同時に更新する。
// 構造体のパディングを含めない。呼出し元は独立アンカーと個体別MACで最新画像を検証する。
using Byte=std::uint8_t;
using Word=std::uint32_t;
using Image=std::array<Byte,305>;
using vault_directory::get32;
using vault_directory::put32;
struct Record {
	VaultOwner::Record owner{};
	WrappedVaultKey recovery{};
	ManagerAttemptRecord attempts{},rescue{};
	bool valid(const VaultBinding& b,Byte limit) const{
		const auto& a=attempts;
		const auto& r=rescue;
		const auto h=vault_data_detail::header({b.vault,1,b.generation},32);
		const auto& v=owner.verifier.record.bytes;
		return limit && b.purpose==VaultUnlock::Owner && vault_wrap_detail::valid(b) &&
			a.credentialGeneration==b.generation && r.credentialGeneration==b.generation &&
			a.revision && r.revision && a.remaining<=limit && r.remaining<=limit &&
			owner.iterations>=ManagerKdfMin && owner.iterations<=ManagerKdfMax &&
			manager_credential_detail::nonzero(owner.salt) && std::equal(h.begin(),h.end(),v.begin()) &&
			vault_data_detail::nonzero(v.data()+h.size(),vault_data_detail::NonceSize) &&
			vault_format_detail::valid(owner.wrapped,b) &&
			vault_format_detail::valid(recovery,vault_recovery_detail::recoveryBinding(b));
	}
	bool encode(Image& out,const VaultBinding& b,Byte limit) const{
		VaultSlotsImage slots;
		if(!valid(b,limit) || !encodeVaultSlots(slots,{owner.wrapped,recovery},b)){ return false; }
		out={{'K','C','O','W',1,limit,attempts.remaining,rescue.remaining}};
		put32(out.data()+8,b.generation);
		put32(out.data()+12,attempts.revision);
		put32(out.data()+16,rescue.revision);
		put32(out.data()+20,owner.iterations);
		std::copy(owner.salt.begin(),owner.salt.end(),out.begin()+24);
		const auto& v=owner.verifier.record.bytes;
		std::copy(v.begin(),v.end(),out.begin()+40);
		std::copy(slots.begin(),slots.end(),out.begin()+133);
		return true;
	}
	bool decode(const Image& in,const VaultBinding& b,Byte limit){
		const std::array<Byte,6> header{{'K','C','O','W',1,limit}};
		VaultKeySlots slots;
		if(!std::equal(header.begin(),header.end(),in.begin()) || get32(in.data()+8)!=b.generation ||
			!decodeVaultSlots(slots,b,in.data()+133,in.size()-133)){ return false; }
		Record next;
		next.attempts={b.generation,get32(in.data()+12),in[6]};
		next.rescue={b.generation,get32(in.data()+16),in[7]};
		next.owner.iterations=get32(in.data()+20);
		std::copy_n(in.data()+24,next.owner.salt.size(),next.owner.salt.begin());
		auto& v=next.owner.verifier.record.bytes;
		std::copy_n(in.data()+40,v.size(),v.begin());
		next.owner.wrapped=slots.owner;
		next.recovery=slots.recovery;
		if(!next.valid(b,limit)){ return false; }
		*this=next;
		return true;
	}
};
static_assert(40+VaultDataImage<32>{}.bytes.size()==133 && 133+VaultSlotsImage{}.size()==Image{}.size(),"owner layout");
}}}
