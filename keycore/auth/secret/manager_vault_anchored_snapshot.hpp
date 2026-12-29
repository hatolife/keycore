#pragma once
#include "manager_owner_anchored_log.hpp"
#include "manager_paired_views.hpp"
#include "manager_vault_data.hpp"
#include "manager_vault_snapshot.hpp"
namespace keycore {
// 独立した巻戻し拒否アンカーを持つ認証済みLog専用。通常Flashだけのログを代用しない。
// 保存庫ID・レコードIDは信頼済み設定から与え、排他・許可・乱数・未登録確認は呼出し側が保証する。
namespace vault_snapshot_detail {
template<std::size_t N,std::size_t Count,class Log,class Virgin> class AnchoredStore {
	using Image=VaultDataImage<N>;
	using Snapshot=VaultSnapshot<N,Count>;
	using Payload=typename Log::Payload;
	Log& log_;
	Virgin virgin_;
	Snapshot format_;
	const std::array<std::uint8_t,16> vault_;
	const std::uint32_t record_;
	bool fault_=false;
	VaultDataBinding binding(std::uint32_t generation) const{ return {vault_,record_,generation}; }
	// 最新世代は認証済みLogの画像からのみ取得する。AEADと内部形式の両方を検査する。
	template<class Aead> bool decodeCurrent(SecretBuffer<N>& out,std::uint32_t& generation,const Payload& image,const SecretBuffer<32>& dek,Aead& aead){
		std::uint32_t g=0;
		for(unsigned i=0;i<4;++i){ g|=static_cast<std::uint32_t>(image[25+i])<<(8*i); }
		typename Snapshot::Records views{};
		if(!vault_data_detail::openScratch(out,binding(g),dek,image.data(),image.size(),aead) || !format_.decode(views,out)){ out.clear(); return false; }
		generation=g; return true;
	}
	template<class Guard> OwnerLogWrite write(const Payload* before,const Payload& after,Guard guard){
		const auto result=log_.append(before,after,guard);
		if(result==OwnerLogWrite::Uncertain){ fault_=true; }
		return result;
	}
public:
	using Records=typename Snapshot::Records;
	AnchoredStore(Log& log,Virgin virgin,const std::array<VaultSnapshotSpec,Count>& specs,const std::array<std::uint8_t,16>& vault,std::uint32_t record):log_(log),virgin_(virgin),format_(specs),vault_(vault),record_(record){}
	AnchoredStore(const AnchoredStore&)=delete;
	AnchoredStore& operator=(const AnchoredStore&)=delete;
	// 空のLogだけでは初回登録を許可しない。保存の確定直前にも製造状態を照合する。
	template<class Aead,class Rng,class Guard> OwnerLogWrite provision(const SecretBuffer<32>& dek,const Records& records,Aead& aead,Rng& rng,Guard guard){
		if(fault_){ return OwnerLogWrite::Uncertain; }
		if(!guard() || !virgin_()){ return OwnerLogWrite::Denied; }
		SecretBuffer<N> candidate; Image image;
		if(!format_.encodeDisjoint(candidate,records) || !sealVaultData(image,binding(1),dek,candidate,aead,rng)){ return OwnerLogWrite::Failed; }
		candidate.clear();
		return write(nullptr,image.bytes,[&](){ return virgin_() && guard(); });
	}
	// 現用画像を読み出して検証し、指定世代が一致する場合のみ次世代を比較交換する。
	template<class Aead,class Rng,class Guard> OwnerLogWrite replace(std::uint32_t expected,const SecretBuffer<32>& dek,const Records& records,Aead& aead,Rng& rng,Guard guard){
		if(fault_){ return OwnerLogWrite::Uncertain; }
		if(!guard()){ return OwnerLogWrite::Denied; }
		if(!expected || expected==0xffffffffu){ return OwnerLogWrite::Failed; }
		Payload before{}; std::uint32_t current=0; SecretBuffer<N> candidate; Image image;
		if(log_.load(before)!=OwnerLogState::Ready || !decodeCurrent(candidate,current,before,dek,aead)){ return OwnerLogWrite::Failed; }
		if(current!=expected){ return OwnerLogWrite::Conflict; }
		candidate.clear();
		if(!guard()){ return OwnerLogWrite::Denied; }
		if(!format_.encodeDisjoint(candidate,records) || !sealVaultData(image,binding(expected+1),dek,candidate,aead,rng)){ return OwnerLogWrite::Failed; }
		candidate.clear();
		return write(&before,image.bytes,[&](){ return guard(); });
	}
	// 認証済み最新世代だけを返す。許可失効・破損・確定結果不明の場合は平文を返さない。
	template<class Aead,class Guard> bool load(SecretBuffer<N>& out,std::uint32_t& generation,const SecretBuffer<32>& dek,Aead& aead,Guard guard){
		generation=0;
		if(out.data()==dek.data()){ return false; }
		out.clear();
		if(fault_ || !guard()){ return false; }
		Payload image{}; SecretBuffer<N> candidate; std::uint32_t g=0;
		if(log_.load(image)!=OwnerLogState::Ready || !decodeCurrent(candidate,g,image,dek,aead) || !guard()){ return false; }
		std::copy_n(candidate.data(),N,out.data()); generation=g; return true;
	}
	bool decode(Records& records,const SecretBuffer<N>& snapshot) const{ return format_.decode(records,snapshot); }
};
} // namespace vault_snapshot_detail
// 独立アンカー版の既存APIを維持する。
template<std::size_t N,std::size_t Count,std::size_t Page,class Backend,class Auth,class Anchor,class Virgin,unsigned Slots=2> class VaultAnchoredSnapshotStore:public vault_snapshot_detail::AnchoredStore<N,Count,ManagerOwnerAnchoredLog<N+vault_data_detail::HeaderSize+vault_data_detail::NonceSize+vault_data_detail::TagSize,Page,Backend,Auth,Anchor,Slots>,Virgin> {
	using Base=vault_snapshot_detail::AnchoredStore<N,Count,ManagerOwnerAnchoredLog<N+vault_data_detail::HeaderSize+vault_data_detail::NonceSize+vault_data_detail::TagSize,Page,Backend,Auth,Anchor,Slots>,Virgin>;
public:
	using Base::Base;
};
// ペア版の初回登録は専用経路だけが行う。Viewは片側の初回登録を拒否する。
template<std::size_t N,std::size_t Count,class Pair,class Virgin> using VaultPairedSnapshotStore=vault_snapshot_detail::AnchoredStore<N,Count,ManagerPairedDataView<Pair>,Virgin>;
}
