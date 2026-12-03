#pragma once
#include <tap_dance_image.hpp>
namespace keycore {
// 保存予約時のKCTDを全検証して拘束する。Sourceは信頼済みの割当表を参照する保存アダプターとする。
// StagedDeferredSaveのKCKM拘束と併用する。未選択構成にTap Danceへの依存を追加しない。
template<std::size_t Capacity> class DanceSaveTarget {
	static_assert(Capacity>0 && Capacity<=(0xffffu-16u)/DanceRecordSize,"invalid dance capacity");
	const std::uint32_t board_;
	std::array<std::uint8_t,16+DanceRecordSize*Capacity> image_{};
	std::size_t size_=0;
public:
	explicit DanceSaveTarget(std::uint32_t board):board_(board){}
	template<class Source> bool capture(const DynamicKeymap& map,const Source& source){
		size_=0;
		const auto count=source.danceCount();
		if(!board_ || count>Capacity){ return false; }
		const auto size=danceImageSize(map,count);
		std::size_t actual=0;
		if(!size || !source.exportDanceImage(map,image_.data(),size) || !validateDanceImage(map,board_,image_.data(),size,Capacity,actual) || actual!=count){ return false; }
		size_=size; return true;
	}
	// IRQ内の最終許可検査からも使用する。ソースの比較処理はRAM参照のみとする。
	template<class Source> bool matches(const DynamicKeymap& map,const Source& source) const{ return size_ && source.matchesDanceImage(map,image_.data(),size_); }
};
}
