#pragma once
#include <history_compact_snapshot.hpp>
#include <history_snapshot_resize.hpp>
namespace keycore {
// 固定長形式と同じ編集規則を借用ビューに適用する。候補生成だけを行い、物理操作の許可を生成しない。
template<class Codec> class HistoryCompactEdit {
	using View=typename Codec::View;
	using Entry=typename Codec::Entry;
	using Payload=typename Codec::Payload;
	using S=HistoryEditStatus;
	using R=HistorySnapshotResizeStatus;
	struct ImagePolicy {
		static bool equalBytes(const std::uint8_t* a,const std::uint8_t* b,std::size_t n){ return !n || std::equal(a,a+n,b); }
		static bool equal(const Entry& a,const Entry& b){ return a.danceSize==b.danceSize && a.extensionsSize==b.extensionsSize && equalBytes(a.keymap,b.keymap,Codec::KeymapSize) && equalBytes(a.dance,b.dance,a.danceSize) && equalBytes(a.extensions,b.extensions,a.extensionsSize); }
		static void assign(Entry& a,const Entry& b){ a.keymap=b.keymap; a.dance=b.dance; a.danceSize=b.danceSize; a.extensions=b.extensions; a.extensionsSize=b.extensionsSize; }
	};
public:
	// 旧画像の別名と容量超過を拒否し、失敗時は候補を変更しない。
	static S build(const Codec& codec,const Payload& expected,std::uint32_t board,std::uint32_t revision,const HistoryCapacityGeometry& geometry,const HistoryEditRequest& request,InputExtensionsConfig& scratch,Payload& candidate){
		View v{}; if(&expected==&candidate || !codec.decode(board,geometry,expected,scratch,v)){ return S::Invalid; }
		const auto result=HistoryEditPlan<View,ImagePolicy>::apply(v,revision,request);
		if(result!=S::Ready){ return result; }
		const auto bytes=codec.measure(board,geometry,v,scratch);
		if(!bytes){ return S::Invalid; }
		if(bytes>candidate.size()){ return S::CapacityExceeded; }
		return codec.encode(board,geometry,v,scratch,candidate)?S::Ready:S::Invalid;
	}
	// 縮小時の削除対象は既存の明示選択ルールで検査する。実際の使用バイト数も別に返す。
	static R resize(const Codec& codec,const Payload& expected,std::uint32_t board,std::uint32_t revision,const HistoryCapacityGeometry& geometry,HistoryLimits requested,const std::uint32_t* selected,std::size_t selectedCount,InputExtensionsConfig& scratch,Payload& candidate,std::size_t& usedBytes){
		usedBytes=0; View v{};
		if(&expected==&candidate || !codec.decode(board,geometry,expected,scratch,v)){ return R::Invalid; }
		if(v.revision!=revision){ return R::Conflict; }
		if(!requested.profiles){ return R::Invalid; }
		if(requested.profiles>v.entries.size() || requested.history>v.entries.size()-requested.profiles){ return R::CapacityExceeded; }
		std::array<HistoryResizeEntry,std::tuple_size<decltype(v.entries)>::value> info{};
		for(std::size_t i=0;i<v.count;++i){ info[i]=v.entries[i].info; }
		const auto plan=planHistoryResize(geometry,v.limits,requested,info.data(),v.count,selected,selectedCount);
		switch(plan.status){
		case HistoryResizeStatus::CapacityExceeded: return R::CapacityExceeded;
		case HistoryResizeStatus::Protected: return R::Protected;
		case HistoryResizeStatus::SelectionRequired: return R::SelectionRequired;
		case HistoryResizeStatus::Ready: case HistoryResizeStatus::ConfirmationRequired: break;
		default: return R::Invalid;
		}
		if(v.limits.history==requested.history && v.limits.profiles==requested.profiles){ usedBytes=v.usedBytes; return R::Unchanged; }
		if(v.revision==UINT32_MAX){ return R::CapacityExceeded; }
		std::size_t count=0;
		for(std::size_t i=0;i<v.count;++i){
			bool remove=false; for(std::size_t j=0;j<selectedCount;++j){ if(v.entries[i].info.id==selected[j]){ remove=true; break; } }
			if(!remove){ v.entries[count++]=v.entries[i]; }
		}
		v.count=count; v.limits=requested; ++v.revision;
		const auto bytes=codec.measure(board,geometry,v,scratch);
		if(!bytes){ return R::Invalid; }
		if(bytes>candidate.size()){ return R::CapacityExceeded; }
		if(!codec.encode(board,geometry,v,scratch,candidate)){ return R::Invalid; }
		usedBytes=bytes; return R::Ready;
	}
};
}
