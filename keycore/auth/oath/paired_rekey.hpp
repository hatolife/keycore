#pragma once
#include "paired_enrollment.hpp"
namespace keycore {
template<std::size_t G,std::size_t O> struct OathPairedTransitionImages {
	VaultSlotsImage slots{}; typename OathPairedData<G,O>::Image data{};
};
// 最新の認証済み所有者スロットと両保存庫から、新しいルート鍵・復旧キーによる暗号化候補だけを作る。
// 再認証、復旧キー確認、物理承認、排他、全解除リース失効は上位処理の責務とする。
template<std::size_t G,std::size_t O,std::size_t GC,std::size_t Slots,std::size_t Capacity,class Aead,class Rng,class Transform,class Guard>
bool prepareOathPairedRekeyImages(OathPairedTransitionImages<G,O>& out,SecretBuffer<32>& token,const OathPairedTransitionImages<G,O>& current,VaultBinding owner,const VaultDataBinding& general,const VaultDataBinding& oath,const SecretBuffer<32>& oldKey,const SecretBuffer<32>& newKey,const VaultSnapshot<G,GC>& generalFormat,const VaultSnapshot<O,Slots+2>& oathFormat,const OathBoundRegistryRecords<Slots,Capacity>& registry,Aead& aead,Rng& rng,Transform transform,Guard guard){
	using namespace vault_transition_detail;
	if(&token==&oldKey || &token==&newKey){ return false; } token.clear();
	if(&out==&current || !guard() || !compatible(owner,general) || !compatible(owner,oath) || owner.generation==0xffffffffu || equal(oldKey,newKey)){ return false; }
	VaultKeySlots slots,next; SecretBuffer<32> oldRoot,root,recovery,recoveryKey,oldRecoveryRoot;
	if(!decodeVaultSlots(slots,owner,current.slots.data(),current.slots.size()) || !unwrapVaultKey(oldRoot,slots.owner,owner,oldKey,aead) || !guard() || !vault_recovery_detail::randomSecret(root,rng) || equal(root,oldRoot) || equal(root,oldKey) || equal(root,newKey)){ return false; }
	OathPairedTransitionImages<G,O> candidate;
	if(!rekeyOathPairedData<G,O>(candidate.data,current.data,general,oath,oldRoot,root,generalFormat,oathFormat,registry,aead,rng,transform,guard) || !guard()){ return false; }
	const auto previous=owner; ++owner.generation;
	if(!vault_recovery_detail::prepare(next,recovery,owner,newKey,root,nullptr,aead,rng) || equal(recovery,oldRoot) || equal(recovery,oldKey) || equal(recovery,newKey) || !deriveRecoveryWrappingKey(recovery,recoveryKey) || unwrapVaultKey(oldRecoveryRoot,slots.recovery,vault_recovery_detail::recoveryBinding(previous),recoveryKey,aead) || !encodeVaultSlots(candidate.slots,next,owner) || !guard()){ return false; }
	out=candidate; std::copy_n(recovery.data(),recovery.size(),token.data()); return true;
}
// 資格情報の既存検証を維持し、同じ期待ペアから作成した両暗号文を1回のCASで確定する。
// 生HTTP入力の受け口ではない。候補の認証付き生成、復旧キー保管確認、書込み許可とリース失効は信頼済み呼出し元が保証する。
template<std::size_t G,std::size_t O,class Pair,class Permit,class Virgin> class OathPairedRekeyStore {
	using Codec=OathPairedData<G,O>;
	using Data=typename Codec::Image;
	using PairImage=typename Pair::Payload;
	struct RekeyLog {
		Pair& pair; const Data& before; const Data& after;
		OwnerLogState load(ManagerOwnerImage& out){ PairImage current; const auto state=pair.load(current); if(state==OwnerLogState::Ready){ out=current.owner; } return state; }
		template<class Guard> OwnerLogWrite append(const ManagerOwnerImage* expected,const ManagerOwnerImage& next,Guard guard){
			if(pair.commitUncertain()){ return OwnerLogWrite::Uncertain; }
			if(!expected || !guard()){ return OwnerLogWrite::Denied; }
			PairImage current; const auto state=pair.load(current);
			if(state==OwnerLogState::Fault){ return OwnerLogWrite::Failed; }
			if(state!=OwnerLogState::Ready || current.owner!=*expected || current.data!=before){ return OwnerLogWrite::Conflict; }
			PairImage candidate; candidate.owner=next; candidate.data=after; return pair.append(&current,candidate,guard);
		}
	};
	Pair& pair_; Permit permit_; Virgin virgin_; const std::uint8_t limit_;
	// 各保存庫の個体・レコード・形式を維持し、データ世代は両方とも1だけ進む。
	template<class Image> static bool advances(const Image& before,const Image& after,const std::array<std::uint8_t,16>& vault){
		const auto generation=[](const Image& p){ std::uint32_t g=0; for(unsigned i=0;i<4;++i){ g|=std::uint32_t(p[25+i])<<(8*i); } return g; };
		const auto g=generation(before); return g && g!=0xffffffffu && generation(after)==g+1 && std::equal(before.begin(),before.begin()+25,after.begin()) && std::equal(vault.begin(),vault.end(),before.begin()+5);
	}
public:
	OathPairedRekeyStore(Pair& pair,Permit permit,Virgin virgin,std::uint8_t limit):pair_(pair),permit_(permit),virgin_(virgin),limit_(limit){}
	template<class Guard> EnrollmentCommit commitChange(const RecoverySnapshot& before,const RecoverySnapshot& next,const Data& oldData,const Data& newData,Guard guard){
		if(pair_.commitUncertain()){ return EnrollmentCommit::Uncertain; }
		typename Codec::General g,ng; typename Codec::Oath o,no;
		if(!Codec::decode(oldData,g,o) || !Codec::decode(newData,ng,no) || !advances(g,ng,before.binding.vault) || !advances(o,no,before.binding.vault)){ return EnrollmentCommit::Failed; }
		RekeyLog log{pair_,oldData,newData}; ManagerOwnerStore<RekeyLog,Permit,Virgin> store(log,permit_,virgin_,limit_); return store.commitChange(before,next,guard);
	}
};
}
