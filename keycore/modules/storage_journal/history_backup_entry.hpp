#pragma once
#include <history_snapshot_import.hpp>
namespace keycore {
// KCE v1は単一世代の機種とKCHの64B管理情報・設定画像を格納する暗号化バックアップ内部形式。
// 暗号化・完全性確認・出力の許可・平文消去は呼出し側が担当する。
template<class Snapshot> class HistoryBackupEntry {
	using Entry=typename Snapshot::Entry;
	using Image=typename Snapshot::Image;
	static constexpr std::size_t ImageBytes=std::tuple_size<Image>::value;
	template<class Validator> static bool valid(const Entry& e,std::uint32_t board,Validator validator){
		HistoryEditRequest name; name.nameLength=e.nameLength; name.name=e.name;
		return board && e.info.id && (e.info.kind==HistoryEntryKind::Profile || (e.info.kind==HistoryEntryKind::History && !e.info.active)) && history_edit_detail::validName(name) && validator(board,e.image.data(),e.image.size());
	}
public:
	using Bytes=std::array<std::uint8_t,16+64+ImageBytes>;
	// 選択された1項目だけを出力し、他の履歴・認証情報・未使用領域を収録しない。
	template<class Validator> static bool encode(const Snapshot& snapshot,std::uint32_t source,std::uint32_t board,const HistoryCapacityGeometry& g,Bytes& out,Validator validator){
		using namespace history_snapshot_detail;
		if(!source || !snapshot.valid(board,g,validator)){ return false; }
		for(std::size_t i=0;i<snapshot.count;++i){
			const auto& e=snapshot.entries[i];
			if(e.info.id!=source){ continue; }
			if(!valid(e,board,validator)){ return false; }
			out.fill(0); auto* p=out.data(); p[0]='K'; p[1]='C'; p[2]='E'; p[3]=1;
			write32(p+4,board); write32(p+8,ImageBytes);
			auto* q=p+16; write32(q,e.info.id);
			if(e.info.kind==HistoryEntryKind::Profile){ q[4]|=1; }
			if(e.info.active){ q[4]|=2; }
			if(e.info.protectedEntry){ q[4]|=4; }
			if(e.info.recoveryRequired){ q[4]|=8; }
			q[5]=e.nameLength; std::copy(e.name.begin(),e.name.end(),q+8); std::copy(e.image.begin(),e.image.end(),q+64);
			return true;
		}
		return false;
	}
	// 不正入力時は出力を無効化し、部分復号済みの画像を使用させない。
	template<class Validator> static bool decode(const Bytes& in,std::uint32_t board,Entry& out,Validator validator){
		using namespace history_snapshot_detail;
		out={};
		const auto* p=in.data(); const auto* q=p+16;
		if(!board || p[0]!='K' || p[1]!='C' || p[2]!='E' || p[3]!=1 || read32(p+4)!=board || read32(p+8)!=ImageBytes || !zero(p+12,4) || (q[4]&0xf0) || !zero(q+6,2) || !zero(q+40,24)){ return false; }
		out.info={read32(q),HistoryEntryKind::History,(q[4]&2)!=0,(q[4]&4)!=0,(q[4]&8)!=0};
		if(q[4]&1){ out.info.kind=HistoryEntryKind::Profile; }
		out.nameLength=q[5]; std::copy_n(q+8,out.name.size(),out.name.begin()); std::copy_n(q+64,ImageBytes,out.image.begin());
		if(!valid(out,board,validator)){ out={}; return false; }
		return true;
	}
};
}
