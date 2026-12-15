#pragma once
#include "manager_inventory_binding.hpp"
#include "manager_inventory_schema.hpp"
#include "manager_vault_transition.hpp"
namespace keycore {
// 旧DEK由来の照合表は新DEKで再利用できない。明示確認済みの場合だけ照合表を除去する候補を生成する。
// 台帳ID・日時・コメント・関連付け等の公開台帳部分は変更しない。再照合は別の認証済み操作で行う。
namespace inventory_rekey_detail {
template<bool Recovery,std::size_t C> bool prepare(SecretBuffer<C>& out,std::size_t& size,const std::uint8_t* p,std::size_t n,const SecretBuffer<32>& oldDek,const std::array<std::uint8_t,16>& vault,bool detachConfirmed){
	using namespace inventory_schema_detail;
	size=0; if(out.data()==oldDek.data()){ return false; }
	Document d(p,n); if(!d.read() || !schema(d,Recovery) || n>C){ return false; }
	const auto bindings=d.get(1,"bindings"),inv=d.get(1,"inventory");
	if(!d.count(bindings)){ SecretBuffer<C> candidate; std::copy_n(p,n,candidate.data()); out.clear(); std::copy_n(candidate.data(),n,out.data()); size=n; return true; }
	if(!detachConfirmed){ return false; }
	SecretBuffer<32> key,check; SecretBuffer<64> hex;
	if(!deriveInventoryBindingKey(key,oldDek,vault) || !inventoryBindingKeyCheck(check,key)){ return false; }
	const char digits[]="0123456789abcdef";
	for(std::size_t i=0;i<check.size();++i){ hex.data()[2*i]=digits[check.data()[i]>>4]; hex.data()[2*i+1]=digits[check.data()[i]&15]; }
	if(mbedtls_ct_memcmp(hex.data(),d.data(d.get(1,"key_check"))+1,hex.size())!=0){ return false; }
	const char head[]="{\"version\":1,\"inventory\":"; const char tail[]=",\"bindings\":{},\"key_check\":null}";
	const auto length=sizeof(head)-1+d.length(inv)+sizeof(tail)-1;
	if(length>C){ return false; }
	SecretBuffer<C> candidate; auto* dest=candidate.data(); std::memcpy(dest,head,sizeof(head)-1); dest+=sizeof(head)-1;
	std::copy_n(d.data(inv),d.length(inv),dest); dest+=d.length(inv); std::memcpy(dest,tail,sizeof(tail)-1);
	Document next(candidate.data(),length); if(!next.read() || !schema(next,Recovery) || !d.rawEqual(inv,next,next.get(1,"inventory"))){ return false; }
	out.clear(); std::copy_n(candidate.data(),length,out.data()); size=length; return true;
}
}
// 既存の製品呼出しはv4を拒否する。対応表を保持する経路は保護保存の明示構成に限る。
template<std::size_t C> bool prepareInventoryRekeyDocument(SecretBuffer<C>& out,std::size_t& size,const std::uint8_t* p,std::size_t n,const SecretBuffer<32>& oldDek,const std::array<std::uint8_t,16>& vault,bool detachConfirmed){
	return inventory_rekey_detail::prepare<false>(out,size,p,n,oldDek,vault,detachConfirmed);
}
// 1個の台帳レコードと、DEK非依存と明示した残りのレコードだけを許可する。
// 未知のレコードや別のDEK依存データを黙って維持しない。製品のスキーマごとに方針を定義する。
template<std::size_t N,std::size_t Count,std::size_t Capacity,std::uint32_t Id,bool Recovery=false> class VaultInventoryRekeyPolicy {
	static_assert(Count>0 && Capacity>0 && Capacity<=N && Id!=0,"invalid rekey geometry");
	VaultSnapshot<N,Count> format_; std::array<std::uint32_t,Count-1> independent_; std::array<std::uint8_t,16> vault_; bool detachConfirmed_;
public:
	VaultInventoryRekeyPolicy(const std::array<VaultSnapshotSpec,Count>& specs,const std::array<std::uint32_t,Count-1>& independent,const std::array<std::uint8_t,16>& vault,bool detachConfirmed):format_(specs),independent_(independent),vault_(vault),detachConfirmed_(detachConfirmed){}
	bool operator()(SecretBuffer<N>& plain,const SecretBuffer<32>& oldDek,const SecretBuffer<32>&){
		typename VaultSnapshot<N,Count>::Records records{}; if(!format_.decode(records,plain)){ return false; }
		SecretBuffer<Capacity> candidate; std::size_t size=0; bool found=false;
		for(auto& record:records){
			if(record.id==Id){
				if(!inventory_rekey_detail::prepare<Recovery>(candidate,size,record.data,record.size,oldDek,vault_,detachConfirmed_)){ return false; }
				record.data=candidate.data(); record.size=size; found=true;
			}else if(std::find(independent_.begin(),independent_.end(),record.id)==independent_.end()){ return false; }
		}
		return found && format_.encode(plain,records);
	}
};
}
