#pragma once
#include "manager_inventory_binding.hpp"
#include "manager_inventory_schema.hpp"
#include <keycore/manager_cm_backend.hpp>
namespace keycore {
enum class InventoryCmLookupResult { Match, Missing, Invalid };
namespace inventory_cm_detail {
inline void hex(SecretBuffer<65>& out,const SecretBuffer<32>& in){ const char digits[]="0123456789abcdef"; for(unsigned i=0;i<32;++i){ out.data()[2*i]=digits[in.data()[i]>>4]; out.data()[2*i+1]=digits[in.data()[i]&15]; } out.data()[64]=0; }
inline bool equalText(const inventory_schema_detail::Document& d,unsigned i,const ManagerPasskeyText& value){
	if(d.type(i)!='"'){ return false; }
	std::size_t n=0; for(std::size_t k=1;k+1<d.length(i);++k){ auto c=d.data(i)[k]; if(c=='\\'){ c=d.data(i)[++k]; } if(n==value.size || c!=static_cast<unsigned char>(value.data[n++])){ return false; } }
	return n==value.size;
}
}
// CM権限・個体認証済みの借用行を排他区間内で照合する。識別子やタグを外へ返さない。
// 呼出し側は同一世代の保存庫とCM行を取得し、結果使用前に両権限を再確認する。
inline InventoryCmLookupResult resolveInventoryCm(SecretBuffer<33>& out,const std::uint8_t* p,std::size_t n,const SecretBuffer<32>& key,const std::array<std::uint8_t,32>& device,const ManagerPasskeyText& deviceName,const ManagerCmRecord& row){
	using R=InventoryCmLookupResult; using namespace inventory_schema_detail;
	out.clear(); Document d(p,n);
	if(!row.valid() || !deviceName.valid() || !text(reinterpret_cast<const std::uint8_t*>(deviceName.data),deviceName.size,128,true,false) || !d.read() || !schema(d)){ return R::Invalid; }
	SecretBuffer<32> check,tag; SecretBuffer<65> hexCheck,hexTag;
	if(!inventoryBindingKeyCheck(check,key) || !inventoryBindingTag(tag,key,device,reinterpret_cast<const std::uint8_t*>(row.display.rp.data),row.display.rp.size,row.credential,row.credentialSize,row.user,row.userSize)){ return R::Invalid; }
	const auto bindings=d.get(1,"bindings"),stored=d.get(1,"key_check");
	if(!d.count(bindings)){ return R::Missing; }
	inventory_cm_detail::hex(hexCheck,check); unsigned diff=0; for(unsigned i=0;i<64;++i){ diff|=hexCheck.data()[i]^d.data(stored)[i+1]; }
	if(diff){ return R::Invalid; }
	inventory_cm_detail::hex(hexTag,tag); const auto id=d.get(bindings,reinterpret_cast<const char*>(hexTag.data())); if(!id){ return R::Missing; }
	const auto item=findItem(d,d.get(d.get(1,"inventory"),"items"),id);
	if(!item || !d.literal(d.get(item,"presence"),"present") || !inventory_cm_detail::equalText(d,d.get(item,"device"),deviceName) || !inventory_cm_detail::equalText(d,d.get(item,"rp_id"),row.display.rp) || !inventory_cm_detail::equalText(d,d.get(item,"service"),row.display.service) || !inventory_cm_detail::equalText(d,d.get(item,"account"),row.display.account)){ return R::Invalid; }
	std::memcpy(out.data(),d.data(id)+1,32); return R::Match;
}
}
