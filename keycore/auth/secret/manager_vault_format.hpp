#pragma once
#include "manager_vault_recovery.hpp"
namespace keycore {
using VaultSlotsImage=std::array<std::uint8_t,172>;
namespace vault_format_detail {
constexpr std::size_t SlotSize=86;
inline bool valid(const WrappedVaultKey& record,const VaultBinding& expected){ return record.version==1 && vault_wrap_detail::valid(expected) && vault_wrap_detail::same(record.binding,expected) && vault_wrap_detail::nonzero(record.nonce); }
inline void encode(const WrappedVaultKey& record,std::uint8_t* out){
	const auto header=vault_wrap_detail::aad(record.binding);
	std::copy(header.begin(),header.end(),out); std::copy(record.nonce.begin(),record.nonce.end(),out+26);
	std::copy(record.ciphertext.begin(),record.ciphertext.end(),out+38); std::copy(record.tag.begin(),record.tag.end(),out+70);
}
inline bool decode(WrappedVaultKey& record,const VaultBinding& expected,const std::uint8_t* in){
	const auto header=vault_wrap_detail::aad(expected);
	if(!std::equal(header.begin(),header.end(),in)){ return false; }
	record.version=1; record.binding=expected;
	std::copy_n(in+26,record.nonce.size(),record.nonce.begin()); std::copy_n(in+38,record.ciphertext.size(),record.ciphertext.begin()); std::copy_n(in+70,record.tag.size(),record.tag.begin());
	return valid(record,expected);
}
}
// 版付き固定長形式。保存庫IDと最新世代は信頼済み外部保存層から受け取る。
inline bool encodeVaultSlots(VaultSlotsImage& out,const VaultKeySlots& slots,const VaultBinding& owner){
	using namespace vault_format_detail;
	if(owner.purpose!=VaultUnlock::Owner || !valid(slots.owner,owner) || !valid(slots.recovery,vault_recovery_detail::recoveryBinding(owner))){ return false; }
	encode(slots.owner,out.data()); encode(slots.recovery,out.data()+SlotSize); return true;
}
// 構造検査だけを行う。暗号文・タグの完全性は必ずunwrapVaultKeyで確認する。
inline bool decodeVaultSlots(VaultKeySlots& out,const VaultBinding& owner,const std::uint8_t* data,std::size_t size){
	using namespace vault_format_detail;
	if(!data || size!=VaultSlotsImage{}.size() || owner.purpose!=VaultUnlock::Owner || !vault_wrap_detail::valid(owner)){ return false; }
	VaultKeySlots candidate;
	if(!decode(candidate.owner,owner,data) || !decode(candidate.recovery,vault_recovery_detail::recoveryBinding(owner),data+SlotSize)){ return false; }
	out=candidate; return true;
}
}
