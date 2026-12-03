#pragma once
#ifndef SS44_TAP_DANCE_PREVIEW
#error SS44 history runtime requires Tap Dance configuration support
#endif
#include "runtime.hpp"
#include <history_configuration_image.hpp>
namespace ss44 {
// 48KiB保存のKCHI画像と実MasterのRAM設定の変換を行う。Flash操作と保存許可は別経路とする。
template<class MasterType> class HistoryRuntimeAdapter {
public:
	using Codec=keycore::HistoryConfigurationImage<16+4*KeyCount*Layers,DanceCapacity>;
	using Image=Codec::Image;
	using Legacy=Codec::Legacy;
private:
	MasterType& master_;
	keycore::DynamicKeymap& map_;
	Codec codec_;
public:
	HistoryRuntimeAdapter(MasterType& master,keycore::DynamicKeymap& map):master_(master),map_(map),codec_(map){}
	// 呼出し側の作業領域を再利用し、KCTDは出力画像の末尾へ直接生成する。失敗した画像は無効にする。
	bool capture(Legacy& scratch,Image& out) const{
		out[0]=0;
		const auto count=master_.danceCount();
		if(count>DanceCapacity || map_.keys()!=KeyCount || map_.layers()!=Layers || !keycore::saveKeymap(map_,BoardId,scratch.data(),scratch.size())){ return false; }
		const auto size=keycore::danceImageSize(map_,count);
		auto* dance=out.data()+Codec::HeaderBytes+scratch.size();
		return size && master_.exportDanceImage(map_,dance,size) && codec_.pack(BoardId,scratch,dance,size,out);
	}
	// 現用設定の切替は外側タスクで認証・物理許可・USB完了を確認した後だけ実行する。
	bool apply(const Image& image,std::uint32_t now,bool allowed,bool remoteReleased){
		typename Codec::View v{};
		return allowed && remoteReleased && codec_.view(BoardId,image.data(),image.size(),v) && master_.applyConfigurationImage(map_,v.keymap,v.keymapSize,v.dance,v.danceSize,now,allowed,remoteReleased);
	}
	// 起動時の信頼済み読み取り処理専用。両画像の検証後、通常入力開始前のMasterにだけ反映する。
	bool restoreAtBoot(const Image& image){
		Codec::View v{};
		return codec_.view(BoardId,image.data(),image.size(),v) && master_.restoreConfigurationAtBoot(map_,v.keymap,v.keymapSize,v.dance,v.danceSize);
	}
};
using HistoryRuntime=HistoryRuntimeAdapter<Master>;
}
