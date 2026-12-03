#pragma once
#include <tap_dance_image.hpp>
#include <algorithm>
#include <array>
#include <cstring>
namespace keycore {
// KCHI v1は16Bヘッダー、固定長KCKM、可変長KCTD、ゼロ埋めで構成する。認証情報は含まない。
template<std::size_t KeymapBytes,std::size_t MaxDanceEntries> class HistoryConfigurationImage {
	static_assert(KeymapBytes>=16 && KeymapBytes<=0xffffu-32u,"invalid keymap image length");
	static_assert(MaxDanceEntries<=(0xffffu-32u-KeymapBytes)/DanceRecordSize,"invalid dance capacity");
	const DynamicKeymap& map_;
public:
	static constexpr std::size_t HeaderBytes=16;
	static constexpr std::size_t MaxDanceBytes=16+MaxDanceEntries*DanceRecordSize;
	static constexpr std::size_t ImageBytes=HeaderBytes+KeymapBytes+MaxDanceBytes;
	using Legacy=std::array<std::uint8_t,KeymapBytes>;
	using Image=std::array<std::uint8_t,ImageBytes>;
	struct View { const std::uint8_t* keymap=nullptr; std::size_t keymapSize=0; const std::uint8_t* dance=nullptr; std::size_t danceSize=0; };
	explicit HistoryConfigurationImage(const DynamicKeymap& map):map_(map){}
	// 検証済み画像を固定長の正規形へ変換する。失敗時に出力は変更しない。
	bool pack(std::uint32_t board,const Legacy& keymap,const std::uint8_t* dance,std::size_t danceSize,Image& out) const{
		std::size_t n=0;
		if(!board || !validateKeymapImage(map_,board,keymap.data(),keymap.size()) || danceSize>MaxDanceBytes || !validateDanceImage(map_,board,dance,danceSize,MaxDanceEntries,n)){ return false; }
		auto* p=out.data();
		std::memmove(p+HeaderBytes+KeymapBytes,dance,danceSize);
		std::fill(p+HeaderBytes+KeymapBytes+danceSize,p+ImageBytes,0);
		std::copy(keymap.begin(),keymap.end(),p+HeaderBytes);
		p[0]='K'; p[1]='C'; p[2]='H'; p[3]='I'; p[4]=1; p[5]=p[6]=p[7]=0;
		imageWrite32(p+8,KeymapBytes); imageWrite32(p+12,static_cast<std::uint32_t>(danceSize));
		return true;
	}
	// 旧KCKMをそのまま保持し、割当のないKCTDを補う。物理Flashには触れない。
	bool fromLegacy(std::uint32_t board,const Legacy& old,Image& out) const{
		std::array<std::uint8_t,16> empty{};
		return saveDanceImage(map_,board,nullptr,0,empty.data(),empty.size()) && pack(board,old,empty.data(),empty.size(),out);
	}
	// 全画像を検証してから読取り専用ビューを返す。入力の寿命は呼出し側が管理する。
	bool view(std::uint32_t board,const std::uint8_t* in,std::size_t size,View& out) const{
		out={};
		if(!board || !in || size!=ImageBytes || in[0]!='K' || in[1]!='C' || in[2]!='H' || in[3]!='I' || in[4]!=1 || in[5] || in[6] || in[7] || imageRead32(in+8)!=KeymapBytes){ return false; }
		const auto danceSize=imageRead32(in+12);
		if(danceSize<16 || danceSize>MaxDanceBytes || !validateKeymapImage(map_,board,in+HeaderBytes,KeymapBytes)){ return false; }
		std::size_t n=0;
		const auto* dance=in+HeaderBytes+KeymapBytes;
		if(!validateDanceImage(map_,board,dance,danceSize,MaxDanceEntries,n) || !std::all_of(dance+danceSize,in+ImageBytes,[](std::uint8_t b){ return b==0; })){ return false; }
		out={in+HeaderBytes,KeymapBytes,dance,danceSize}; return true;
	}
	bool operator()(std::uint32_t board,const std::uint8_t* in,std::size_t size) const{ View v{}; return view(board,in,size,v); }
};
}
