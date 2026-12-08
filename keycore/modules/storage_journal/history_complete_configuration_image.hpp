#pragma once
#include <history_compact_snapshot.hpp>
namespace keycore {
// KCHI v2は承認対象の全設定を固定長の正規形にする。履歴管理情報・秘密情報・実行状態を含めない。
// KCH v2の可変長格納とは独立させ、旧KCHI v1とは版を明示して区別する。
template<class Codec> class HistoryCompleteConfigurationImage {
public:
	static constexpr std::size_t HeaderBytes=24;
	static constexpr std::size_t ImageBytes=HeaderBytes+Codec::KeymapSize+Codec::MaxDanceSize+InputExtensionsImage::MaxBytes;
	using Image=std::array<std::uint8_t,ImageBytes>;
	using Entry=typename Codec::Entry;
private:
	static bool overlaps(const std::uint8_t* out,const std::uint8_t* data,std::size_t size){
		if(!data || !size){ return false; }
		const auto a=reinterpret_cast<std::uintptr_t>(out),b=reinterpret_cast<std::uintptr_t>(data);
		return b>=a?b-a<ImageBytes:a-b<size;
	}
public:
	// 候補の全検証後にだけ出力する。別名の入力を拒否する。
	static bool encodeTo(const Codec& codec,std::uint32_t board,const Entry& e,InputExtensionsConfig& scratch,std::uint8_t* out,std::size_t capacity){
		if(!out || capacity<ImageBytes || !codec.validConfiguration(board,e,scratch) || overlaps(out,e.keymap,Codec::KeymapSize) || overlaps(out,e.dance,e.danceSize) || overlaps(out,e.extensions,e.extensionsSize)){ return false; }
		std::fill_n(out,ImageBytes,0); auto* p=out; p[0]='K'; p[1]='C'; p[2]='H'; p[3]='I'; p[4]=2;
		imageWrite32(p+8,Codec::KeymapSize); imageWrite32(p+12,static_cast<std::uint32_t>(e.danceSize)); imageWrite32(p+16,static_cast<std::uint32_t>(e.extensionsSize));
		p+=HeaderBytes; std::copy_n(e.keymap,Codec::KeymapSize,p); p+=Codec::KeymapSize; std::copy_n(e.dance,e.danceSize,p); p+=e.danceSize;
		if(e.extensionsSize){ std::copy_n(e.extensions,e.extensionsSize,p); }
		return true;
	}
	static bool encode(const Codec& codec,std::uint32_t board,const Entry& e,InputExtensionsConfig& scratch,Image& out){ return encodeTo(codec,board,e,scratch,out.data(),out.size()); }
	// 旧版を暗黙に受理せず、全検証が成功した場合だけ借用ビューを返す。
	static bool viewFrom(const Codec& codec,std::uint32_t board,const std::uint8_t* p,std::size_t size,InputExtensionsConfig& scratch,Entry& out){
		out={}; if(!p || size!=ImageBytes){ return false; }
		if(p[0]!='K' || p[1]!='C' || p[2]!='H' || p[3]!='I' || p[4]!=2 || !history_snapshot_detail::zero(p+5,3) || imageRead32(p+8)!=Codec::KeymapSize || !history_snapshot_detail::zero(p+20,4)){ return false; }
		const auto dance=imageRead32(p+12),extensions=imageRead32(p+16);
		if(dance<16 || dance>Codec::MaxDanceSize || extensions>InputExtensionsImage::MaxBytes){ return false; }
		Entry e{}; e.keymap=p+HeaderBytes; e.dance=e.keymap+Codec::KeymapSize; e.danceSize=dance; e.extensionsSize=extensions;
		if(extensions){ e.extensions=e.dance+dance; }
		const auto used=HeaderBytes+Codec::KeymapSize+dance+extensions;
		if(!history_snapshot_detail::zero(p+used,size-used) || !codec.validConfiguration(board,e,scratch)){ return false; }
		out=e; return true;
	}
	static bool view(const Codec& codec,std::uint32_t board,const Image& image,InputExtensionsConfig& scratch,Entry& out){ return viewFrom(codec,board,image.data(),image.size(),scratch,out); }
};
}
