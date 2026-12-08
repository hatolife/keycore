#pragma once
#include <history_configuration_image.hpp>
#include <history_snapshot.hpp>
#include <keycore/input_extensions_image.hpp>
#include <cstring>
namespace keycore {
// KCH v2候補。従来の固定ジャーナルPayload内に実サイズのKCKM/KCTD/KCIXを順に格納する。
// 既存KCH v1と同じ物理配置・コミット位置を使うが、製品の保存入口・自動移行には未接続。
template<std::size_t KeymapBytes,std::size_t MaxDanceEntries,std::size_t MaxEntries> class HistoryCompactSnapshot {
	using Codec=HistoryConfigurationImage<KeymapBytes,MaxDanceEntries>;
	using LegacySnapshot=HistorySnapshot<Codec::ImageBytes,MaxEntries>;
	static constexpr std::size_t HeaderBytes=32, MetadataBytes=64;
	const DynamicKeymap& map_;
	const std::uint64_t reserved_;
	Codec legacy_;
public:
	using Payload=typename LegacySnapshot::Payload;
	static constexpr std::size_t KeymapSize=KeymapBytes, MaxDanceSize=Codec::MaxDanceBytes, LegacyImageBytes=Codec::ImageBytes;
	struct Entry {
		HistoryResizeEntry info{};
		std::uint8_t nameLength=0;
		std::array<std::uint8_t,32> name{};
		const std::uint8_t* keymap=nullptr;
		const std::uint8_t* dance=nullptr;
		std::size_t danceSize=0;
		const std::uint8_t* extensions=nullptr;
		std::size_t extensionsSize=0;
	};
	struct View {
		std::uint32_t board=0,revision=0;
		HistoryLimits limits{};
		std::size_t count=0,usedBytes=0;
		std::array<Entry,MaxEntries> entries{};
	};
	explicit HistoryCompactSnapshot(const DynamicKeymap& map,std::uint64_t reserved):map_(map),reserved_(reserved),legacy_(map){}
private:
	static bool inside(const Payload& out,const std::uint8_t* p,std::size_t n){
		if(!p || !n){ return false; }
		const auto a=reinterpret_cast<std::uintptr_t>(out.data()), b=reinterpret_cast<std::uintptr_t>(p);
		return b>=a?b-a<out.size():a-b<n;
	}
	bool validEntry(std::uint32_t board,const Entry& e,InputExtensionsConfig& scratch) const{ return history_snapshot_detail::validName(e.name,e.nameLength) && validConfiguration(board,e,scratch); }
public:
	// 管理情報を除いた全設定の検証を、保存形式と承認対象画像で共有する。
	bool validConfiguration(std::uint32_t board,const Entry& e,InputExtensionsConfig& scratch) const{
		std::size_t n=0;
		if(!board || !validateKeymapImage(map_,board,e.keymap,KeymapBytes) || e.danceSize<16 || e.danceSize>Codec::MaxDanceBytes || !validateDanceImage(map_,board,e.dance,e.danceSize,MaxDanceEntries,n)){ return false; }
		// KCIXなしは旧画像から移行した拡張なしの設定を表す。実行時に評価割当を復活させない。
		return !e.extensionsSize ? !e.extensions : InputExtensionsImage::decode(board,map_.keys(),map_.layers(),reserved_,e.extensions,e.extensionsSize,scratch);
	}
	// KCHI v1の設定を複製せず借用し、旧形式に存在しない入力拡張を空として扱う。
	bool viewLegacyConfiguration(std::uint32_t board,const std::uint8_t* in,std::size_t size,Entry& out) const{
		out={}; typename Codec::View v{}; if(!legacy_.view(board,in,size,v)){ return false; }
		out.keymap=v.keymap; out.dance=v.dance; out.danceSize=v.danceSize; return true;
	}
	// 枠数の制約と実際の総バイト数を別に検査する。収まらない場合も必要サイズを返す。
	std::size_t measure(std::uint32_t board,const HistoryCapacityGeometry& geometry,const View& v,InputExtensionsConfig& scratch) const{
		if(!board || v.board!=board || !v.revision || !v.count || v.count>MaxEntries || !v.limits.profiles || v.limits.profiles>MaxEntries || v.limits.history>MaxEntries-v.limits.profiles || geometry.imageBytes!=Codec::ImageBytes || geometry.entryMetadataBytes!=MetadataBytes || geometry.bankMetadataBytes!=HeaderBytes || estimateHistoryCapacity(geometry,0,MaxEntries).status!=HistoryCapacityStatus::Fits){ return 0; }
		std::array<HistoryResizeEntry,MaxEntries> info{}; std::size_t total=HeaderBytes;
		for(std::size_t i=0;i<v.count;++i){ const auto& e=v.entries[i]; if(!validEntry(board,e,scratch)){ return 0; } info[i]=e.info; total+=MetadataBytes+KeymapBytes+e.danceSize+e.extensionsSize; }
		if(planHistoryResize(geometry,v.limits,v.limits,info.data(),v.count).status!=HistoryResizeStatus::Ready){ return 0; }
		return total;
	}
	// 入力画像を借用するため、出力は別領域を要求する。全検証と容量確認後にだけ出力する。
	bool encode(std::uint32_t board,const HistoryCapacityGeometry& geometry,const View& v,InputExtensionsConfig& scratch,Payload& out) const{
		using namespace history_snapshot_detail;
		const auto total=measure(board,geometry,v,scratch);
		if(!total || total>out.size()){ return false; }
		for(std::size_t i=0;i<v.count;++i){ const auto& e=v.entries[i]; if(inside(out,e.keymap,KeymapBytes) || inside(out,e.dance,e.danceSize) || inside(out,e.extensions,e.extensionsSize)){ return false; } }
		out.fill(0); auto* p=out.data(); p[0]='K'; p[1]='C'; p[2]='H'; p[3]=2;
		write32(p+4,v.board); write32(p+8,v.revision); write32(p+12,v.limits.history); write32(p+16,v.limits.profiles); write32(p+20,static_cast<std::uint32_t>(v.count)); write32(p+24,static_cast<std::uint32_t>(total));
		auto* q=p+HeaderBytes;
		for(std::size_t i=0;i<v.count;++i){
			const auto& e=v.entries[i]; write32(q,e.info.id);
			if(e.info.kind==HistoryEntryKind::Profile){ q[4]|=1; } if(e.info.active){ q[4]|=2; } if(e.info.protectedEntry){ q[4]|=4; } if(e.info.recoveryRequired){ q[4]|=8; }
			q[5]=e.nameLength; std::copy(e.name.begin(),e.name.end(),q+8); write32(q+40,static_cast<std::uint32_t>(e.danceSize)); write32(q+44,static_cast<std::uint32_t>(e.extensionsSize));
			q+=MetadataBytes; std::copy_n(e.keymap,KeymapBytes,q); q+=KeymapBytes; std::copy_n(e.dance,e.danceSize,q); q+=e.danceSize;
			if(e.extensionsSize){ std::copy_n(e.extensions,e.extensionsSize,q); q+=e.extensionsSize; }
		}
		return true;
	}
	// 画像を複製せず借用ビューを返す。入力Payloadの寿命と不変性は呼出し側が保証する。
	bool decode(std::uint32_t board,const HistoryCapacityGeometry& geometry,const Payload& in,InputExtensionsConfig& scratch,View& out) const{
		using namespace history_snapshot_detail;
		out={}; const auto* p=in.data(); const auto n=read32(p+20),total=read32(p+24);
		if(p[0]!='K' || p[1]!='C' || p[2]!='H' || p[3]!=2 || !n || n>MaxEntries || total<HeaderBytes || total>in.size() || !zero(p+28,4) || !zero(p+total,in.size()-total)){ return false; }
		View v{}; v.board=read32(p+4); v.revision=read32(p+8); v.limits={read32(p+12),read32(p+16)}; v.count=n;
		std::size_t offset=HeaderBytes;
		for(std::size_t i=0;i<n;++i){
			if(offset>total || total-offset<MetadataBytes+KeymapBytes){ return false; }
			const auto* q=p+offset; auto& e=v.entries[i];
			if((q[4]&0xf0) || !zero(q+6,2) || !zero(q+48,16)){ return false; }
			e.info.id=read32(q); e.info.kind=HistoryEntryKind::History; if(q[4]&1){ e.info.kind=HistoryEntryKind::Profile; }
			e.info.active=(q[4]&2)!=0; e.info.protectedEntry=(q[4]&4)!=0; e.info.recoveryRequired=(q[4]&8)!=0; e.nameLength=q[5]; std::copy_n(q+8,e.name.size(),e.name.begin());
			e.danceSize=read32(q+40); e.extensionsSize=read32(q+44); offset+=MetadataBytes; e.keymap=p+offset; offset+=KeymapBytes;
			if(e.danceSize>total-offset){ return false; } e.dance=p+offset; offset+=e.danceSize;
			if(e.extensionsSize>total-offset){ return false; } if(e.extensionsSize){ e.extensions=p+offset; offset+=e.extensionsSize; }
		}
		if(offset!=total || measure(board,geometry,v,scratch)!=total){ return false; }
		v.usedBytes=total; out=v; return true;
	}
	// 旧8KiBのKCKMを空Dance・空拡張の現用プロファイルへ変換する。
	bool fromLegacyKeymap(std::uint32_t board,const HistoryCapacityGeometry& geometry,HistoryLimits limits,const std::array<std::uint8_t,KeymapBytes>& keys,InputExtensionsConfig& scratch,Payload& out) const{
		std::array<std::uint8_t,16> dance{};
		if(!saveDanceImage(map_,board,nullptr,0,dance.data(),dance.size())){ return false; }
		View v{}; v.board=board; v.revision=1; v.limits=limits; v.count=1;
		auto& e=v.entries[0]; e.info={1,HistoryEntryKind::Profile,true,false,false}; e.keymap=keys.data(); e.dance=dance.data(); e.danceSize=dance.size();
		return encode(board,geometry,v,scratch,out);
	}
	// 旧KCH v1を複製せず検証し、同じ借用ビューを返す。失敗時にはビューを公開しない。
	bool viewLegacy(std::uint32_t board,const HistoryCapacityGeometry& geometry,const Payload& in,InputExtensionsConfig& scratch,View& out) const{
		using namespace history_snapshot_detail;
		out={}; const auto* p=in.data(); const auto n=read32(p+20); constexpr auto stride=MetadataBytes+Codec::ImageBytes;
		if(p[0]!='K' || p[1]!='C' || p[2]!='H' || p[3]!=1 || read32(p+24)!=Codec::ImageBytes || !zero(p+28,4) || !n || n>MaxEntries || !zero(p+HeaderBytes+n*stride,(MaxEntries-n)*stride)){ return false; }
		View v{}; v.board=read32(p+4); v.revision=read32(p+8); v.limits={read32(p+12),read32(p+16)}; v.count=n;
		for(std::size_t i=0;i<n;++i){
			const auto* q=p+HeaderBytes+i*stride; auto& e=v.entries[i]; typename Codec::View image{};
			if((q[4]&0xf0) || !zero(q+6,2) || !zero(q+40,24) || !legacy_.view(board,q+MetadataBytes,Codec::ImageBytes,image)){ return false; }
			e.info.id=read32(q); e.info.kind=HistoryEntryKind::History; if(q[4]&1){ e.info.kind=HistoryEntryKind::Profile; }
			e.info.active=(q[4]&2)!=0; e.info.protectedEntry=(q[4]&4)!=0; e.info.recoveryRequired=(q[4]&8)!=0; e.nameLength=q[5]; std::copy_n(q+8,e.name.size(),e.name.begin());
			e.keymap=image.keymap; e.dance=image.dance; e.danceSize=image.danceSize;
		}
		if(!measure(board,geometry,v,scratch)){ return false; }
		v.usedBytes=HeaderBytes+n*stride; out=v; return true;
	}
	// 旧画像を完全検証してから前方へ詰める。旧画像の別コピーや20KiB級の追加作業領域を必要としない。
	// 明示移行でだけ改訂を増やす。失敗時は入力画像を変更しない。
	bool migrateLegacyInPlace(std::uint32_t board,const HistoryCapacityGeometry& geometry,InputExtensionsConfig& scratch,Payload& image) const{
		using namespace history_snapshot_detail;
		View v{}; if(!viewLegacy(board,geometry,image,scratch,v) || v.revision==UINT32_MAX){ return false; }
		const auto total=measure(board,geometry,v,scratch);
		if(!total || total>image.size()){ return false; }
		auto* p=image.data(); auto* q=p+HeaderBytes;
		// 各移動先は旧レコード内の元位置より前にあり、後続レコードには到達しない。
		for(std::size_t i=0;i<v.count;++i){
			const auto& e=v.entries[i]; const auto* old=p+HeaderBytes+i*(MetadataBytes+Codec::ImageBytes);
			std::memmove(q,old,MetadataBytes); write32(q+40,static_cast<std::uint32_t>(e.danceSize));
			q+=MetadataBytes; std::memmove(q,e.keymap,KeymapBytes); q+=KeymapBytes; std::memmove(q,e.dance,e.danceSize); q+=e.danceSize;
		}
		std::fill(q,p+image.size(),0); p[3]=2; write32(p+8,v.revision+1); write32(p+24,static_cast<std::uint32_t>(total)); return true;
	}
	// 拡張割当を含まないKCH v2だけを、全履歴を維持して旧形式へ戻す候補とする。
	// 固定長に戻すため末尾から展開する。拡張画像が一つでもあれば入力を変更せず拒否する。
	bool downgradeInPlace(std::uint32_t board,const HistoryCapacityGeometry& geometry,InputExtensionsConfig& scratch,Payload& image) const{
		using namespace history_snapshot_detail;
		View v{}; if(!decode(board,geometry,image,scratch,v) || v.revision==UINT32_MAX){ return false; }
		for(std::size_t i=0;i<v.count;++i){ if(v.entries[i].extensionsSize){ return false; } }
		auto* p=image.data(); constexpr auto stride=MetadataBytes+Codec::ImageBytes;
		for(std::size_t i=v.count;i>0;--i){
			const auto& e=v.entries[i-1]; auto* q=p+HeaderBytes+(i-1)*stride; auto* base=q+MetadataBytes;
			// 移動先は元位置より後ろになる。Danceを先に退避し、未処理の前方レコードを維持する。
			auto* dance=base+Codec::HeaderBytes+KeymapBytes;
			std::memmove(dance,e.dance,e.danceSize); std::fill(dance+e.danceSize,base+Codec::ImageBytes,0);
			std::memmove(base+Codec::HeaderBytes,e.keymap,KeymapBytes);
			std::fill_n(base,Codec::HeaderBytes,0); base[0]='K'; base[1]='C'; base[2]='H'; base[3]='I'; base[4]=1;
			write32(base+8,KeymapBytes); write32(base+12,static_cast<std::uint32_t>(e.danceSize));
			std::memmove(q,e.keymap-MetadataBytes,MetadataBytes); std::fill(q+40,q+MetadataBytes,0);
		}
		std::fill(p+HeaderBytes+v.count*stride,p+image.size(),0); p[3]=1; write32(p+8,v.revision+1); write32(p+24,Codec::ImageBytes); return true;
	}
	// 旧KCH v1の全履歴・名称・ID・保護状態を維持したRAM上の移行候補を作る。Flash操作は行わない。
	bool fromLegacy(std::uint32_t board,const HistoryCapacityGeometry& geometry,const LegacySnapshot& old,InputExtensionsConfig& scratch,Payload& out) const{
		if(!old.valid(board,geometry,legacy_)){ return false; }
		View v{}; v.board=old.board; v.revision=old.revision; v.limits=old.limits; v.count=old.count;
		for(std::size_t i=0;i<old.count;++i){ const auto& a=old.entries[i]; auto& e=v.entries[i]; typename Codec::View image{}; if(!legacy_.view(board,a.image.data(),a.image.size(),image)){ return false; } e.info=a.info; e.nameLength=a.nameLength; e.name=a.name; e.keymap=image.keymap; e.dance=image.dance; e.danceSize=image.danceSize; }
		return encode(board,geometry,v,scratch,out);
	}
};
}
