#pragma once
#include "paired_data.hpp"
#include "bound_registry_records.hpp"
#include "vault_key.hpp"
namespace keycore {
// 一般データとOATH台帳の初回暗号文を作る。ルート鍵は所有者登録の信頼済み内部処理からだけ受け取る。
// ここでは保存しない。所有者画像と同じペアLogの初回確定へ渡す。
template<std::size_t G,std::size_t O,std::size_t GC,std::size_t Slots,std::size_t Capacity,class Aead,class Rng,class Guard>
bool prepareOathPairedData(typename OathPairedData<G,O>::Image& out,const VaultDataBinding& general,const VaultDataBinding& oath,const SecretBuffer<32>& root,const VaultSnapshot<G,GC>& generalFormat,const typename VaultSnapshot<G,GC>::Records& generalRecords,const VaultSnapshot<O,Slots+2>& oathFormat,const std::array<std::uint32_t,Slots+2>& ids,const OathBoundRegistryRecords<Slots,Capacity>& registry,Aead& aead,Rng& rng,Guard guard){
	if(!guard() || general.generation!=1 || oath.generation!=1 || general.vault!=oath.vault || general.record==oath.record){ return false; }
	VaultDataImage<G> g; VaultDataImage<O> o;
	{
		SecretBuffer<G> plain;
		if(!generalFormat.encodeDisjoint(plain,generalRecords) || !guard() || !sealVaultData(g,general,root,plain,aead,rng)){ return false; }
	}
	{
		SecretBuffer<32> dek; SecretBuffer<O> plain; typename OathBoundRegistryRecords<Slots,Capacity>::Image image; typename VaultSnapshot<O,Slots+2>::Records records{};
		for(std::size_t i=0;i<ids.size();++i){ records[i].id=ids[i]; }
		if(!OathVaultKey(oath.vault,oath.record).derive(dek,root) || !registry.initialize(records,image) || !oathFormat.encodeDisjoint(plain,records) || !guard() || !sealVaultData(o,oath,dek,plain,aead,rng)){ return false; }
	}
	return guard() && OathPairedData<G,O>::encode(out,g.bytes,o.bytes);
}
// 鍵変更では認証済み最新画像を両方検証し、新しいルート鍵で再暗号化する。HOTPカウンターと割当を維持する。
// generalTransformは一般保存庫内のルート鍵依存レコードの移行方針。資格情報との一括確定と旧リース失効は上位処理の責務。
template<std::size_t G,std::size_t O,std::size_t GC,std::size_t Slots,std::size_t Capacity,class Aead,class Rng,class Transform,class Guard>
bool rekeyOathPairedData(typename OathPairedData<G,O>::Image& out,const typename OathPairedData<G,O>::Image& current,VaultDataBinding general,VaultDataBinding oath,const SecretBuffer<32>& oldRoot,const SecretBuffer<32>& newRoot,const VaultSnapshot<G,GC>& generalFormat,const VaultSnapshot<O,Slots+2>& oathFormat,const OathBoundRegistryRecords<Slots,Capacity>& registry,Aead& aead,Rng& rng,Transform generalTransform,Guard guard){
	if(&out==&current || !guard() || general.vault!=oath.vault || general.record==oath.record || general.generation==0xffffffffu || oath.generation==0xffffffffu || std::equal(oldRoot.data(),oldRoot.data()+oldRoot.size(),newRoot.data())){ return false; }
	VaultDataImage<G> g; VaultDataImage<O> o;
	if(!OathPairedData<G,O>::decode(current,g.bytes,o.bytes)){ return false; }
	{
		SecretBuffer<G> plain; typename VaultSnapshot<G,GC>::Records records{};
		if(!vault_data_detail::openScratch(plain,general,oldRoot,g.bytes.data(),g.bytes.size(),aead) || !generalFormat.decode(records,plain) || !guard() || !generalTransform(plain,oldRoot,newRoot) || !generalFormat.decode(records,plain) || !guard()){ return false; }
		++general.generation; if(!sealVaultData(g,general,newRoot,plain,aead,rng)){ return false; }
	}
	{
		SecretBuffer<32> oldDek,newDek; SecretBuffer<O> plain; typename VaultSnapshot<O,Slots+2>::Records records{}; OathRegistryIndex<Slots> index;
		const OathVaultKey key(oath.vault,oath.record);
		if(!key.derive(oldDek,oldRoot) || !key.derive(newDek,newRoot) || std::equal(oldDek.data(),oldDek.data()+oldDek.size(),newDek.data()) || !vault_data_detail::openScratch(plain,oath,oldDek,o.bytes.data(),o.bytes.size(),aead) || !oathFormat.decode(records,plain) || !registry.decode(records,index) || !guard()){ return false; }
		++oath.generation; if(!sealVaultData(o,oath,newDek,plain,aead,rng)){ return false; }
	}
	return guard() && OathPairedData<G,O>::encode(out,g.bytes,o.bytes);
}
}
