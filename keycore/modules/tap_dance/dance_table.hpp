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
	// 内部で生成・全検証済みの予約画像と比較する。CRCの再計算や全画像の作業配列を必要としない。
	// 未信頼の入力に対する形式検証には使用しない。
	bool matchesCaptured(const DynamicKeymap& map,std::uint32_t board,const std::uint8_t* in,std::size_t size) const{
		if(!board || !in || size<16 || size!=danceImageSize(map,count_) || in[0]!='K' || in[1]!='C' || in[2]!='T' || in[3]!='D' || in[4]!=1 || in[5]!=map.layers() || read16(in+6)!=map.keys() || imageRead32(in+8)!=board){ return false; }
		std::array<std::uint8_t,DanceRecordSize> bytes{};
		for(std::size_t i=0;i<count_;++i){ encodeDanceEntry(bytes.data(),entries_[i]); if(!std::equal(bytes.begin(),bytes.end(),in+12+DanceRecordSize*i)){ return false; } }
		return true;
	}
	DanceBinding resolve(const LayerMap& layers,std::size_t key) const{
		const DanceEntry* entry=nullptr;
		layers.resolveLayer(key,[&](std::size_t l,std::size_t k){ entry=find(l,k); return entry!=nullptr; });
		if(entry){ return entry->binding; }
		return {};
	}
};
}
