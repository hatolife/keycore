#pragma once
#include "history_resize.hpp"
#include <array>
#include <algorithm>
namespace keycore {
// KCH v1は32Bのヘッダーと、64Bの管理情報を伴う固定長設定画像の列で構成する。
// CRCとコミットは外側ジャーナルが担当し、認証情報・機密設定は本形式へ格納しない。
namespace history_snapshot_detail {
inline std::uint32_t read32(const std::uint8_t* p){ return std::uint32_t(p[0])|(std::uint32_t(p[1])<<8)|(std::uint32_t(p[2])<<16)|(std::uint32_t(p[3])<<24); }
inline void write32(std::uint8_t* p,std::uint32_t v){ for(unsigned i=0;i<4;++i){ p[i]=static_cast<std::uint8_t>(v>>(8*i)); } }
inline bool zero(const std::uint8_t* p,std::size_t n){ for(std::size_t i=0;i<n;++i){ if(p[i]){ return false; } } return true; }
// 保存・取込・編集の名称はUTF-8の正規符号化と制御文字の不存在を検査する。機密性と表示時のエスケープは上位層が担当する。
inline bool validName(const std::array<std::uint8_t,32>& name,std::size_t length){
	if(length>name.size() || !zero(name.data()+length,name.size()-length)){ return false; }
	for(std::size_t i=0;i<length;){
		std::uint32_t code=name[i++],minimum=0; unsigned rest=0;
		if(code>=0xc2 && code<=0xdf){ code&=0x1f; minimum=0x80; rest=1; }
		else if(code>=0xe0 && code<=0xef){ code&=0x0f; minimum=0x800; rest=2; }
		else if(code>=0xf0 && code<=0xf4){ code&=0x07; minimum=0x10000; rest=3; }
		else if(code>=0x80){ return false; }
		if(rest>length-i){ return false; }
		while(rest--){ const auto b=name[i++]; if((b&0xc0)!=0x80){ return false; } code=(code<<6)|(b&0x3f); }
		if(code<minimum || code>0x10ffff || (code>=0xd800 && code<=0xdfff) || code<0x20 || (code>=0x7f && code<=0x9f)){ return false; }
	}
	return true;
}
}
template<std::size_t ImageBytes,std::size_t MaxEntries> class HistorySnapshot {
	static_assert(ImageBytes>0 && ImageBytes<=0xffffu && MaxEntries>0 && MaxEntries<=64,"invalid history snapshot geometry");
	static constexpr std::size_t EntryBytes=64+ImageBytes;
public:
	using Payload=std::array<std::uint8_t,32+EntryBytes*MaxEntries>;
	using Image=std::array<std::uint8_t,ImageBytes>;
	struct Entry {
		HistoryResizeEntry info{};
		std::uint8_t nameLength=0;
		std::array<std::uint8_t,32> name{};
		Image image{};
	};
	std::uint32_t board=0,revision=0;
	HistoryLimits limits{};
	std::size_t count=0;
	std::array<Entry,MaxEntries> entries{};
	// Validatorは機種・形式・全アクションの妥当性と非機密性を検証する信頼済み処理とする。
	template<class Validator> bool valid(std::uint32_t expectedBoard,const HistoryCapacityGeometry& g,Validator validateImage) const{
		if(!board || board!=expectedBoard || !revision || !count || count>MaxEntries || g.imageBytes!=ImageBytes || g.entryMetadataBytes!=64 || g.bankMetadataBytes!=32 || !limits.profiles || limits.profiles>MaxEntries || limits.history>MaxEntries-limits.profiles || estimateHistoryCapacity(g,0,MaxEntries).status!=HistoryCapacityStatus::Fits){ return false; }
		std::array<HistoryResizeEntry,MaxEntries> info{};
		for(std::size_t i=0;i<count;++i){
			const auto& e=entries[i]; info[i]=e.info;
			if(!history_snapshot_detail::validName(e.name,e.nameLength) || !validateImage(board,e.image.data(),e.image.size())){ return false; }
		}
		return planHistoryResize(g,limits,limits,info.data(),count).status==HistoryResizeStatus::Ready;
	}
	// 未使用領域をゼロで埋めた正規形だけを出力する。失敗時は出力を変更しない。
	template<class Validator> bool encode(Payload& out,std::uint32_t expectedBoard,const HistoryCapacityGeometry& g,Validator validateImage) const{
		using namespace history_snapshot_detail;
		if(!valid(expectedBoard,g,validateImage)){ return false; }
		out.fill(0); auto* p=out.data(); p[0]='K'; p[1]='C'; p[2]='H'; p[3]=1;
		write32(p+4,board); write32(p+8,revision); write32(p+12,limits.history); write32(p+16,limits.profiles); write32(p+20,static_cast<std::uint32_t>(count)); write32(p+24,ImageBytes);
		for(std::size_t i=0;i<count;++i){
			const auto& e=entries[i]; auto* q=p+32+i*EntryBytes;
			write32(q,e.info.id); if(e.info.kind==HistoryEntryKind::Profile){ q[4]|=1; } if(e.info.active){ q[4]|=2; } if(e.info.protectedEntry){ q[4]|=4; } if(e.info.recoveryRequired){ q[4]|=8; }
			q[5]=e.nameLength; std::copy(e.name.begin(),e.name.end(),q+8); std::copy(e.image.begin(),e.image.end(),q+64);
		}
		return true;
	}
	// 復号作業領域は呼出し側で確保する。失敗時は部分復号済みの値を使用できないよう無効化する。
	template<class Validator> bool decode(const Payload& in,std::uint32_t expectedBoard,const HistoryCapacityGeometry& g,Validator validateImage){
		using namespace history_snapshot_detail;
		board=0; revision=0; count=0;
		const auto* p=in.data(); const auto n=read32(p+20);
		if(p[0]!='K' || p[1]!='C' || p[2]!='H' || p[3]!=1 || read32(p+24)!=ImageBytes || !zero(p+28,4) || !n || n>MaxEntries || !zero(p+32+n*EntryBytes,(MaxEntries-n)*EntryBytes)){ return false; }
		for(std::size_t i=0;i<n;++i){
			const auto* q=p+32+i*EntryBytes;
			if(q[4]&0xf0 || !zero(q+6,2) || !zero(q+40,24)){ return false; }
			auto& e=entries[i]; e.info.id=read32(q); e.info.kind=HistoryEntryKind::History; if(q[4]&1){ e.info.kind=HistoryEntryKind::Profile; }
			e.info.active=(q[4]&2)!=0; e.info.protectedEntry=(q[4]&4)!=0; e.info.recoveryRequired=(q[4]&8)!=0; e.nameLength=q[5];
			std::copy_n(q+8,e.name.size(),e.name.begin()); std::copy_n(q+64,ImageBytes,e.image.begin());
		}
		board=read32(p+4); revision=read32(p+8); limits={read32(p+12),read32(p+16)}; count=n;
		if(!valid(expectedBoard,g,validateImage)){ board=0; revision=0; count=0; return false; }
		return true;
	}
	// 異なる長さの旧画像を現用プロファイルへ変換する。変換先の追加作業領域は確保しない。
	template<class Legacy,class Converter,class Validator> bool importConvertedLegacy(const Legacy& old,std::uint32_t expectedBoard,HistoryLimits requested,const HistoryCapacityGeometry& g,Converter convert,Validator validateImage){
		board=0; revision=0; count=0;
		auto& e=entries[0]; e.info={1,HistoryEntryKind::Profile,true,false,false}; e.nameLength=0; e.name.fill(0);
		if(!convert(expectedBoard,old,e.image)){ return false; }
		board=expectedBoard; revision=1; limits=requested; count=1;
		if(!valid(expectedBoard,g,validateImage)){ board=0; revision=0; count=0; return false; }
		return true;
	}
	// 検証済み旧画像を唯一の現用プロファイルへ変換する。永続化や旧領域の消去は行わない。
	template<class Validator> bool importLegacy(const Image& image,std::uint32_t expectedBoard,HistoryLimits requested,const HistoryCapacityGeometry& g,Validator validateImage){
		board=0; revision=0; count=0;
		entries[0]=Entry{}; entries[0].info={1,HistoryEntryKind::Profile,true,false,false}; entries[0].image=image;
		board=expectedBoard; revision=1; limits=requested; count=1;
		if(!valid(expectedBoard,g,validateImage)){ board=0; revision=0; count=0; return false; }
		return true;
	}
};
}
