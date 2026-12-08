#pragma once
#include "registry_records.hpp"
#include "binding_image.hpp"
namespace keycore {
// 末尾に個体専用KCOBを持つ認証済み台帳。従来形式と混同せず、削除時も一つの候補画像を作る。
template<std::size_t Slots,std::size_t Capacity> class OathBoundRegistryRecords {
	using Registry=OathRegistryRecords<Slots>;
	using Index=OathRegistryIndex<Slots>;
	using Codec=OathBindingImage<Capacity>;
	using Bindings=OathKeyBindings<Capacity>;
	OathBindingPolicy policy_;
	template<class Records> static auto prefix(const Records& records)->std::array<typename Records::value_type,Slots+1>{
		std::array<typename Records::value_type,Slots+1> out{}; std::copy_n(records.begin(),out.size(),out.begin()); return out;
	}
	template<class Records,class Prefix> static void applyPrefix(Records& records,const Prefix& p){ std::copy(p.begin(),p.end(),records.begin()); }
	template<class Records,class Permit> bool decodeBindings(const Records& records,const Index& index,Bindings& out,Permit permit) const{
		if(records.size()!=Slots+2){ return false; }
		const auto& r=records[Slots+1];
		return Codec::decode(r.data,r.size,policy_,out.generation(),[&](std::uint64_t id){ return index.find(id)!=Slots; },permit,out);
	}
	template<class Records> bool saveBindings(Records& records,const Index& index,const Bindings& map,typename Codec::Image& image) const{
		if(!Codec::encode(map,policy_,[&](std::uint64_t id){ return index.find(id)!=Slots; },image)){ return false; }
		records[Slots+1].data=image.data(); records[Slots+1].size=image.size(); return true;
	}
public:
	struct Image { typename Registry::Image registry{}; typename Codec::Image bindings{}; };
	static constexpr bool SupportsBindings=true;
	// 台帳全体の検証後にKCOBだけを出力する。許可範囲はボードポリシーから取得する。
	template<class Records> bool exportBindings(const Records& records,std::uint8_t* out,std::size_t cap,std::size_t& written,std::uint64_t& allowed) const{
		if(records.size()!=Slots+2 || !out || cap<Codec::Bytes || records[Slots+1].size!=Codec::Bytes || !records[Slots+1].data){ return false; }
		std::copy_n(records[Slots+1].data,Codec::Bytes,out); written=Codec::Bytes; allowed=policy_.allowed; return true;
	}
	template<class Records> bool matchesBinding(const Records& records,const Index& index,unsigned layer,unsigned key,std::uint64_t id) const{
		Bindings map; return id && decodeBindings(records,index,map,[](){ return true; }) && map.lookup(layer,key)==id;
	}
	explicit OathBoundRegistryRecords(OathBindingPolicy policy):policy_(policy){}
	template<class Records> bool initialize(Records& records,Image& image) const{
		if(records.size()!=Slots+2 || !policy_.valid()){ return false; }
		image.registry=Registry::empty(); records[0].data=image.registry.data(); records[0].size=image.registry.size();
		Bindings map; return saveBindings(records,Index{},map,image.bindings);
	}
	template<class Records> bool decode(const Records& records,Index& out) const{
		if(records.size()!=Slots+2){ return false; }
		Index index; Bindings map;
		if(!Registry::decode(prefix(records),index) || !decodeBindings(records,index,map,[](){ return true; })){ return false; }
		out=index; return true;
	}
	template<class Records> bool insert(Records& records,Image& image,const std::uint8_t* data,std::size_t size,std::uint64_t& id) const{
		Index index; if(!decode(records,index)){ return false; }
		auto p=prefix(records); if(!Registry::insert(p,image.registry,data,size,id)){ return false; }
		applyPrefix(records,p); return true;
	}
	template<class Records> bool erase(Records& records,Image& image,std::uint64_t id) const{
		Index index; Bindings map;
		if(!decode(records,index) || !decodeBindings(records,index,map,[](){ return true; })){ return false; }
		for(unsigned l=0;l<policy_.layers;++l){ for(unsigned k=0;k<policy_.keys;++k){ if(map.lookup(l,k)==id && !map.set(l,k,0)){ return false; } } }
		auto p=prefix(records);
		if(!Registry::erase(p,image.registry,id) || !Registry::decode(p,index) || !saveBindings(records,index,map,image.bindings)){ return false; }
		applyPrefix(records,p); return true;
	}
	// 保存候補だけを編集する。対象IDの存在と物理位置の許可を同じスナップショットで確認する。
	template<class Records> bool setBinding(Records& records,Image& image,unsigned layer,unsigned key,std::uint64_t id) const{
		Index index; Bindings map;
		if(!policy_.permits(layer,key) || !decode(records,index) || (id && index.find(id)==Slots) || !decodeBindings(records,index,map,[](){ return true; }) || !map.set(layer,key,id)){ return false; }
		return saveBindings(records,index,map,image.bindings);
	}
	// 現用割当は真正な保存済み画像からだけ更新する。呼出し側が更新まで出力を禁止する。
	template<class Records,class Permit> bool readBindings(const Records& records,Bindings& out,Permit permit) const{
		Index index; return decode(records,index) && decodeBindings(records,index,out,permit);
	}
};
}
