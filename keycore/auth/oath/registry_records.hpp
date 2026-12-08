#pragma once
#include "registry_index.hpp"
#include "record.hpp"
#include <algorithm>
namespace keycore {
// KCOIとKCOAを同一の認証済みスナップショットで扱う。先頭はKCOI、残りは固定物理スロットとする。
// 候補は借用ビューのみ。呼出し元は排他・操作権限・世代比較交換を保証し、保存確定前に結果を公開しない。
template<std::size_t Slots> class OathRegistryRecords {
	using Index=OathRegistryIndex<Slots>;
	static bool sameAccount(const OathRecordView& a,const OathRecordView& b){
		return a.kind==b.kind && a.issuerSize==b.issuerSize && a.accountSize==b.accountSize && std::equal(a.issuer,a.issuer+a.issuerSize,b.issuer) && std::equal(a.account,a.account+a.accountSize,b.account);
	}
public:
	using Image=typename Index::Image;
	static constexpr bool SupportsBindings=false;
	template<class Records> static bool exportBindings(const Records&,std::uint8_t*,std::size_t,std::size_t&,std::uint64_t&){ return false; }
	// 従来のホスト評価用台帳は永続割当を持たない。
	template<class Records> static bool matchesBinding(const Records&,const Index&,unsigned,unsigned,std::uint64_t){ return true; }
	template<class Records> static bool setBinding(Records&,Image&,unsigned,unsigned,std::uint64_t){ return false; }
	// 外側の保存庫が物理IDと容量を検証した後に、全レコードの論理整合性を検査する。
	template<class Records> static bool decode(const Records& records,Index& out){
		if(records.size()!=Slots+1){ return false; }
		Index index;
		if(!index.decode(records[0].data,records[0].size)){ return false; }
		std::array<OathRecordView,Slots> views{};
		for(std::size_t i=0;i<Slots;++i){
			const auto& r=records[i+1];
			if(!index.idAt(i)){ if(r.size){ return false; } continue; }
			if(!viewOathRecord(r.data,r.size,views[i],true)){ return false; }
			for(std::size_t j=0;j<i;++j){ if(index.idAt(j) && sameAccount(views[i],views[j])){ return false; } }
		}
		out=index; return true;
	}
	// 真正な初回登録にのみ用いる空のインデックスを生成する。
	static Image empty(){ return Index{}.encode(); }
	// 初回登録用の画像を借用させる。
	template<class Records> static bool initialize(Records& records,Image& image){
		if(records.size()!=Slots+1){ return false; }
		image=empty(); records[0].data=image.data(); records[0].size=image.size(); return true;
	}
	// 登録候補は元の秘密バッファから借用する。既存項目の上書きや未選択方式の登録は許可しない。
	template<class Records> static bool insert(Records& records,Image& image,const std::uint8_t* data,std::size_t size,std::uint64_t& id){
		Index index; OathRecordView candidate;
		if(!decode(records,index) || !viewOathRecord(data,size,candidate) || !oathSelected(candidate.kind)){ return false; }
		std::size_t slot=Slots;
		for(std::size_t i=0;i<Slots;++i){
			if(!index.idAt(i)){ if(slot==Slots){ slot=i; } continue; }
			OathRecordView v;
			if(!viewOathRecord(records[i+1].data,records[i+1].size,v,true) || sameAccount(candidate,v)){ return false; }
		}
		std::uint64_t next=0;
		if(!index.insert(slot,next)){ return false; }
		image=index.encode(); records[0].data=image.data(); records[0].size=image.size(); records[slot+1].data=data; records[slot+1].size=size; id=next; return true;
	}
	// 削除済みIDを残存スロットに対応付けない。発行上限は維持する。
	template<class Records> static bool erase(Records& records,Image& image,std::uint64_t id){
		Index index;
		if(!decode(records,index)){ return false; }
		const auto slot=index.find(id);
		if(!index.erase(id)){ return false; }
		image=index.encode(); records[0].data=image.data(); records[0].size=image.size(); records[slot+1].data=nullptr; records[slot+1].size=0; return true;
	}
};
}
