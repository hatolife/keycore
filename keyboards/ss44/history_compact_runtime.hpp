#pragma once
#include "history_runtime.hpp"
#include <history_compact_snapshot.hpp>
#if !defined(SS44_COMBO_MACRO_PREVIEW) || !defined(SS44_ONE_SHOT_OVERRIDE_PREVIEW)
#error Compact history runtime requires all four configurable input extensions
#endif
namespace ss44 {
// 可変長履歴の借用設定を実Masterへ渡す。保存・物理承認・世代確認・排他は上位の責務とする。
template<class MasterType> class HistoryCompactRuntimeAdapter {
public:
	using Codec=keycore::HistoryCompactSnapshot<16+4*KeyCount*Layers,DanceCapacity,10>;
	using Entry=typename Codec::Entry;
	struct Workspace {
		std::array<std::uint8_t,Codec::KeymapSize> keys{};
		std::array<std::uint8_t,Codec::MaxDanceSize> dance{};
		std::array<std::uint8_t,keycore::InputExtensionsImage::MaxBytes> extensions{};
		keycore::InputExtensionsConfig config{};
	};
private:
	MasterType& master_;
	keycore::DynamicKeymap& map_;
	static bool empty(const keycore::InputExtensionsConfig& c){ return !c.comboCount && !c.stepCount && !c.macroCount && !c.triggerCount && !c.overrideCount && c.comboTerm==30 && c.macroKey==64 && !c.tappingTerm && !c.debounceMs && !c.tapOnPress; }
	static bool overlaps(const Workspace& w,const std::uint8_t* data,std::size_t size){
		if(!data || !size){ return false; }
		const auto a=reinterpret_cast<std::uintptr_t>(&w),b=reinterpret_cast<std::uintptr_t>(data);
		return b>=a?b-a<sizeof(w):a-b<size;
	}
	static std::uint64_t reservedKeys(std::uint64_t reserved){ return reserved|ConfigEntryKeys|ConfigApprovalKeys; }
	bool readExtensions(const Entry& e,std::uint64_t reserved,keycore::InputExtensionsConfig& c) const{
		if(!e.extensionsSize){ c.comboCount=c.stepCount=c.triggerCount=c.overrideCount=c.macroCount=0; c.comboTerm=30; c.macroKey=64; c.tappingTerm=c.debounceMs=0; c.tapOnPress=false; return !e.extensions; }
		return keycore::InputExtensionsImage::decode(BoardId,KeyCount,Layers,reservedKeys(reserved),e.extensions,e.extensionsSize,c);
	}
public:
	HistoryCompactRuntimeAdapter(MasterType& master,keycore::DynamicKeymap& map):master_(master),map_(map){}
	// 予約拡大による移行前検査。現用だけでなく全履歴・全プロファイルのKCIXも新集合で検証する。
	bool compatibleReservation(const typename Codec::Payload& image,const keycore::HistoryCapacityGeometry& geometry,
			std::uint64_t reserved,keycore::InputExtensionsConfig& scratch) const{
		Codec shadow(map_,reservedKeys(reserved)); typename Codec::View checked{};
		return shadow.decode(BoardId,geometry,image,scratch,checked);
	}
	// Workspaceの画像寿命中だけ有効なビューを返す。空の既定拡張は旧形式と同じくKCIX長0で表す。
	bool capture(Workspace& w,std::uint64_t reserved,Entry& out) const{
		out={}; const auto size=keycore::danceImageSize(map_,master_.danceCount());
		if(map_.keys()!=KeyCount || map_.layers()!=Layers || !size || size>w.dance.size() || !keycore::saveKeymap(map_,BoardId,w.keys.data(),w.keys.size()) || !master_.exportDanceImage(map_,w.dance.data(),size)){ return false; }
		master_.captureInputExtensions(w.config); const auto n=keycore::InputExtensionsImage::size(w.config);
		if(!n || !keycore::InputExtensionsImage::encode(BoardId,KeyCount,Layers,reservedKeys(reserved),w.config,w.extensions.data(),n)){ return false; }
		out.keymap=w.keys.data(); out.dance=w.dance.data(); out.danceSize=size;
		if(!empty(w.config)){ out.extensions=w.extensions.data(); out.extensionsSize=n; }
		return true;
	}
	// 予約時に検証済みの設定を現在の全設定と比較する。比較先を上書きする作業領域の別名は拒否する。
	bool matches(const Entry& e,Workspace& w,std::uint64_t reserved) const{
		if(!e.keymap || !e.dance || e.danceSize<16 || e.danceSize>Codec::MaxDanceSize || e.extensionsSize>keycore::InputExtensionsImage::MaxBytes || overlaps(w,e.keymap,Codec::KeymapSize) || overlaps(w,e.dance,e.danceSize) || overlaps(w,e.extensions,e.extensionsSize) || !readExtensions(e,reserved,w.config)){ return false; }
		const bool noExtensions=empty(w.config); Entry actual{};
		if(!capture(w,reserved,actual) || actual.danceSize!=e.danceSize || !std::equal(w.keys.begin(),w.keys.end(),e.keymap) || !std::equal(w.dance.begin(),w.dance.begin()+e.danceSize,e.dance)){ return false; }
		if(noExtensions){ return !actual.extensionsSize; }
		return actual.extensionsSize==e.extensionsSize && std::equal(w.extensions.begin(),w.extensions.begin()+e.extensionsSize,e.extensions);
	}
	// KCIXのない旧画像からは拡張なしの状態を復元する。起動時の固定評価割当を残さない。
	bool restoreAtBoot(const Entry& e,std::uint64_t reserved,keycore::InputExtensionsConfig& scratch){
		return readExtensions(e,reserved,scratch) && master_.restoreCompactConfigurationAtBoot(map_,e.keymap,Codec::KeymapSize,e.dance,e.danceSize,scratch,reservedKeys(reserved));
	}
	bool apply(const Entry& e,std::uint64_t reserved,keycore::InputExtensionsConfig& scratch,std::uint32_t now,bool allowed,bool remoteReleased){
		return allowed && remoteReleased && readExtensions(e,reserved,scratch) && master_.applyCompactConfigurationImage(map_,e.keymap,Codec::KeymapSize,e.dance,e.danceSize,scratch,reservedKeys(reserved),now,allowed,remoteReleased);
	}
};
using HistoryCompactRuntime=HistoryCompactRuntimeAdapter<Master>;
}
