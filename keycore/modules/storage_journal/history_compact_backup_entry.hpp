#pragma once
#include <history_complete_configuration_image.hpp>
namespace keycore {
// KCE v2はKCH v2の単一履歴を64B管理情報と正規KCHI v2で表す。暗号化前の内部形式に限定する。
template<class Codec> class HistoryCompactBackupEntry {
	using Complete=HistoryCompleteConfigurationImage<Codec>;
	using Entry=typename Codec::Entry;
	static bool validMetadata(const Entry& e){ return e.info.id && (e.info.kind==HistoryEntryKind::Profile || (e.info.kind==HistoryEntryKind::History && !e.info.active)) && history_snapshot_detail::validName(e.name,e.nameLength); }
	// KCE v1/v2で共通のヘッダーと管理情報を検証する。
	static bool metadata(const std::uint8_t* p,std::uint8_t version,std::size_t size,std::uint32_t board,Entry& e){
		using namespace history_snapshot_detail;
		const auto* q=p+16;
		if(!board || p[0]!='K' || p[1]!='C' || p[2]!='E' || p[3]!=version || read32(p+4)!=board || read32(p+8)!=size || !zero(p+12,4) || (q[4]&0xf0) || !zero(q+6,2) || !zero(q+40,24)){ return false; }
		e.info={read32(q),HistoryEntryKind::History,(q[4]&2)!=0,(q[4]&4)!=0,(q[4]&8)!=0}; if(q[4]&1){ e.info.kind=HistoryEntryKind::Profile; }
		e.nameLength=q[5]; std::copy_n(q+8,e.name.size(),e.name.begin()); return validMetadata(e);
	}
public:
	using LegacyBytes=std::array<std::uint8_t,16+64+Codec::LegacyImageBytes>;
	using Bytes=std::array<std::uint8_t,16+64+Complete::ImageBytes>;
	// 全履歴を検証し、指定IDの設定だけを借用ビューから出力する。失敗時に出力を変更しない。
	static bool encode(const Codec& codec,std::uint32_t board,const HistoryCapacityGeometry& geometry,const typename Codec::View& view,std::uint32_t id,InputExtensionsConfig& scratch,Bytes& out){
		using namespace history_snapshot_detail;
		const auto size=codec.measure(board,geometry,view,scratch);
		if(!id || !size || size>std::tuple_size<typename Codec::Payload>::value){ return false; }
		for(std::size_t i=0;i<view.count;++i){
			const auto& e=view.entries[i]; if(e.info.id!=id){ continue; }
			if(!validMetadata(e) || !Complete::encodeTo(codec,board,e,scratch,out.data()+80,Complete::ImageBytes)){ return false; }
			auto* p=out.data(); std::fill_n(p,80,0); p[0]='K'; p[1]='C'; p[2]='E'; p[3]=2;
			write32(p+4,board); write32(p+8,Complete::ImageBytes);
			auto* q=p+16; write32(q,e.info.id);
			if(e.info.kind==HistoryEntryKind::Profile){ q[4]|=1; } if(e.info.active){ q[4]|=2; } if(e.info.protectedEntry){ q[4]|=4; } if(e.info.recoveryRequired){ q[4]|=8; }
			q[5]=e.nameLength; std::copy(e.name.begin(),e.name.end(),q+8); return true;
		}
		return false;
	}
	// 入力の寿命・不変性を呼出し側が保証する。成功時だけ全設定の借用ビューを公開する。
	static bool decode(const Codec& codec,std::uint32_t board,const Bytes& in,InputExtensionsConfig& scratch,Entry& out){
		out={}; Entry e{};
		if(!Complete::viewFrom(codec,board,in.data()+80,Complete::ImageBytes,scratch,e) || !metadata(in.data(),2,Complete::ImageBytes,board,e)){ return false; }
		out=e; return true;
	}
	// KCE v1を旧KCHIの正規形で検証し、新形式の借用ビューに変換する。
	static bool decode(const Codec& codec,std::uint32_t board,const LegacyBytes& in,InputExtensionsConfig&,Entry& out){
		out={}; Entry e{};
		if(!codec.viewLegacyConfiguration(board,in.data()+80,Codec::LegacyImageBytes,e) || !metadata(in.data(),1,Codec::LegacyImageBytes,board,e)){ return false; }
		out=e; return true;
	}
};
}
