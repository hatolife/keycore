#pragma once
#include <tap_dance_image.hpp>
#include <layer.hpp>
namespace keycore {
// 固定容量の割当表。設定通信と入力処理は同じ実行文脈から呼び出す。
template<std::size_t Capacity> class DanceTable {
	static_assert(Capacity>0,"invalid dance capacity");
	std::array<DanceEntry,Capacity> entries_{};
	std::size_t count_=0;
	const DanceEntry* find(std::size_t layer,std::size_t key) const{
		std::size_t lo=0, hi=count_;
		while(lo<hi){ const auto mid=lo+(hi-lo)/2; const auto& e=entries_[mid]; if(e.layer<layer || (e.layer==layer && e.key<key)){ lo=mid+1; }else{ hi=mid; } }
		if(lo<count_ && entries_[lo].layer==layer && entries_[lo].key==key){ return &entries_[lo]; }
		return nullptr;
	}
public:
	std::size_t count() const{ return count_; }
	static constexpr std::size_t capacity(){ return Capacity; }
	// 物理許可と入力停止の判定は呼出し側で行い、受信内容から生成しない。
	bool apply(const DynamicKeymap& map,std::uint32_t board,const std::uint8_t* in,std::size_t size,bool allowed,bool idle){
		return allowed && idle && loadDanceImage(map,board,in,size,entries_.data(),Capacity,count_);
	}
	bool save(const DynamicKeymap& map,std::uint32_t board,std::uint8_t* out,std::size_t size) const{ return saveDanceImage(map,board,entries_.data(),count_,out,size); }
	DanceBinding resolve(const LayerMap& layers,std::size_t key) const{
		const DanceEntry* entry=nullptr;
		layers.resolveLayer(key,[&](std::size_t l,std::size_t k){ entry=find(l,k); return entry!=nullptr; });
		if(entry){ return entry->binding; }
		return {};
	}
};
}
