#pragma once
#include "manager_inventory_cm_lookup.hpp"
#include <mbedtls/sha256.h>
#include <mbedtls/constant_time.h>
namespace keycore {
namespace recovery_inventory_detail {
// 対象再認証を行う前に、表示した全項目と非公開の識別子を一時的に固定する。
// この値は保存もHTTP送信もしない。永続照合は保存庫の専用HMAC鍵で行う。
inline bool selection(SecretBuffer<32>& out,const ManagerCmRecord& row){
	out.clear();
	if(!row.valid()){ return false; }
	mbedtls_sha256_context ctx; mbedtls_sha256_init(&ctx);
	const char domain[]="KeyCore/CM/v1/import";
	auto part=[&](const void* data,std::size_t n){
		const std::uint8_t size[]={static_cast<std::uint8_t>(n>>8),static_cast<std::uint8_t>(n)};
		return mbedtls_sha256_update(&ctx,size,sizeof(size))==0 &&
			mbedtls_sha256_update(&ctx,static_cast<const std::uint8_t*>(data),n)==0;
	};
	auto field=[&](const ManagerPasskeyText& t){ return part(t.data,t.size); };
	const auto& d=row.display;
	const bool ok=mbedtls_sha256_starts(&ctx,0)==0 && part(domain,sizeof(domain)) &&
		field(d.rp) && field(d.service) && field(d.account) && field(d.name) &&
		part(row.credential,row.credentialSize) && part(row.user,row.userSize) && mbedtls_sha256_finish(&ctx,out.data())==0;
	mbedtls_sha256_free(&ctx);
	if(!ok){ out.clear(); }
	return ok;
}
template<std::size_t C> bool importSelected(SecretBuffer<C>& out,std::size_t& size,const std::uint8_t* p,std::size_t n,
	const std::array<char,33>& id,const SecretBuffer<32>& key,const std::array<std::uint8_t,32>& device,const RecoveryDeviceId& recovery,
	const ManagerPasskeyText& name,const ManagerCmRecord& row,const SecretBuffer<32>& selected){
	using namespace inventory_schema_detail;
	size=0; SecretBuffer<32> actual,tag,check; SecretBuffer<65> tagHex,checkHex;
	RecoveryDeviceIdText encoded;
	if(!selection(actual,row) || mbedtls_ct_memcmp(selected.data(),actual.data(),32)!=0 || !name.valid() ||
		!encodeRecoveryDeviceId(encoded,recovery) || !inventoryBindingKeyCheck(check,key) ||
		!inventoryBindingTag(tag,key,device,reinterpret_cast<const std::uint8_t*>(row.display.rp.data),
			row.display.rp.size,row.credential,row.credentialSize,row.user,row.userSize)){ return false; }
	inventory_cm_detail::hex(tagHex,tag); inventory_cm_detail::hex(checkHex,check);
	Document d(p,n);
	if(!d.read() || !schema(d,true)){ return false; }
	const auto inv=d.get(1,"inventory"),items=d.get(inv,"items"),links=d.get(inv,"replacements"),
		ids=d.get(inv,"device_ids"),bindings=d.get(1,"bindings");
	if(d.count(bindings) && (mbedtls_ct_memcmp(d.data(d.get(1,"key_check"))+1,checkHex.data(),64)!=0 ||
		d.get(bindings,reinterpret_cast<const char*>(tagHex.data())))){ return false; }
	const bool migrate=d.type(d.get(inv,"version"))=='1';
	std::size_t used=0;
	auto append=[&](const void* src,std::size_t len){
		if(len>C-used){ return false; }
		std::memcpy(out.data()+used,src,len); used+=len; return true;
	};
	auto ascii=[&](const char* s){ return append(s,std::strlen(s)); };
	auto field=[&](const ManagerPasskeyText& t){
		if(!ascii("\"")){ return false; }
		for(unsigned i=0;i<t.size;++i){
			if((t.data[i]=='"' || t.data[i]=='\\') && !ascii("\\")){ return false; }
			if(!append(t.data+i,1)){ return false; }
		}
		return ascii("\"");
	};
	auto previous=[&](unsigned i){ return !i || !d.count(i) || (append(d.data(i)+1,d.length(i)-2) && ascii(",")); };
	if(!ascii("{\"version\":1,\"inventory\":{\"version\":4,\"items\":[")){ return false; }
	for(unsigned i=items+1;i<d.next(items);i=d.next(i)){
		if(d.literal(d.get(i,"id"),id.data())){ return false; }
		if(!append(d.data(i),d.length(i)-(migrate?1:0)) || (migrate && !ascii(",\"display_label\":\"\"}")) || !ascii(",")){ return false; }
	}
	// 初回観測を作成日・登録日と取り違えない。信頼可能な時計がなければ全日時を不明として保存。
	if(!ascii("{\"id\":\"") || !append(id.data(),32) || !ascii("\",\"kind\":\"fido2-discoverable\",\"device\":") || !field(name) ||
		!ascii(",\"service\":") || !field(row.display.service) || !ascii(",\"rp_id\":") || !field(row.display.rp) ||
		!ascii(",\"account\":") || !field(row.display.account) ||
		!ascii(",\"comment\":\"\",\"display_label\":\"\",\"source\":\"device\",\"presence\":\"present\","
			"\"pin_configured\":null,\"recovery\":\"pending\",\"times\":{\"created_at\":null,\"registered_at\":null,"
			"\"first_seen_at\":null,\"last_verified_at\":null,\"replaced_at\":null,\"deleted_at\":null,\"last_used_at\":null}}],\"replacements\":") ||
		!(links?append(d.data(links),d.length(links)):ascii("{}")) || !ascii(",\"device_ids\":{") || !previous(ids) ||
		!ascii("\"") || !append(id.data(),32) || !ascii("\":\"") || !append(encoded.data(),36) || !ascii("\"}},\"bindings\":{") ||
		!previous(bindings) || !ascii("\"") || !append(tagHex.data(),64) || !ascii("\":\"") || !append(id.data(),32) ||
		!ascii("\"},\"key_check\":\"") || !append(checkHex.data(),64) || !ascii("\"}")){ return false; }
	size=used; return true;
}
// 全件再列挙が完全な場合だけ、同一個体の項目を「未確認」に戻す。
// 登録先の削除や削除日時は推定しない。再確認には同じHMAC照合と表示内容を要求する。
template<std::size_t C,class Provider,class Guard> bool reconcile(SecretBuffer<C>& out,std::size_t& size,
	const std::uint8_t* p,std::size_t n,const std::array<char,33>& id,const SecretBuffer<32>& key,
	const std::array<std::uint8_t,32>& device,const RecoveryDeviceId& recovery,
	Provider& provider,std::uint64_t grant,std::uint32_t existing,Guard guard){
	using namespace inventory_schema_detail;
	size=0; Document d(p,n);
	if(!guard() || n>C || !d.read() || !schema(d,true)){ return false; }
	const auto inv=d.get(1,"inventory"),items=d.get(inv,"items"),bindings=d.get(1,"bindings");
	const auto stored=d.get(1,"key_check"); SecretBuffer<32> check; SecretBuffer<65> hex;
	if(!d.count(bindings) || !inventoryBindingKeyCheck(check,key)){ return false; }
	inventory_cm_detail::hex(hex,check);
	if(mbedtls_ct_memcmp(d.data(stored)+1,hex.data(),64)!=0){ return false; }
	unsigned tag=0;
	for(unsigned k=bindings+1;k<d.next(bindings);k=d.next(k+1)){
		if(d.literal(k+1,id.data())){ tag=k; break; }
	}
	if(!tag){ return false; }
	const auto item=findItem(d,items,tag+1),presence=d.get(item,"presence");
	if(recoveryDeviceAssociation(d,inv,item,recovery)!=DeviceAssociation::Match ||
		!d.one(presence,{"present","unknown"})){ return false; }
	bool found=false;
	for(std::uint32_t index=0;index<existing;++index){
		if(!guard()){ return false; }
		bool seen=false,ok=false;
		const bool read=provider.withRecord(grant,index,[&](const ManagerCmRecord& row){
			ok=false;
			if(seen || !guard() || !row.valid()){ return false; }
			seen=true; SecretBuffer<32> candidate;
			if(!inventoryBindingTag(candidate,key,device,reinterpret_cast<const std::uint8_t*>(row.display.rp.data),row.display.rp.size,
				row.credential,row.credentialSize,row.user,row.userSize)){ return false; }
			inventory_cm_detail::hex(hex,candidate);
			if(mbedtls_ct_memcmp(d.data(tag)+1,hex.data(),64)==0){
				if(found || !inventory_cm_detail::equalText(d,d.get(item,"rp_id"),row.display.rp) ||
					!inventory_cm_detail::equalText(d,d.get(item,"service"),row.display.service) ||
					!inventory_cm_detail::equalText(d,d.get(item,"account"),row.display.account)){ return false; }
				found=true;
			}
			ok=guard(); return ok;
		});
		if(!read || !seen || !ok || !guard()){ return false; }
	}
	if(found==d.literal(presence,"present") || d.length(presence)!=9){ return false; }
	std::memcpy(out.data(),p,n);
	std::memcpy(out.data()+(d.data(presence)-p)+1,found?"present":"unknown",7);
	size=n; return true;
}
}
}
