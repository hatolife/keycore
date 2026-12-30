#pragma once
#include "ram_mapping.hpp"
#include <history_runtime_codec.hpp>

namespace sss44 {
// 0128。KCHIの検査と準備を走査表とは別の領域で完了する。通信中のRAM試験適用を横取りしない。
class HistoryMapping {
public:
	using Runtime=keycore::HistoryRuntimeCodec<HistoryMapping,AuthBoardId,KeyCount,Layers,DanceLimit>;
	using Codec=Runtime::Codec;
	using Image=Runtime::Image;
	using Legacy=Runtime::Legacy;
private:
	friend Runtime;
	RamMapping& current_;
	std::array<keycore::Action,Layers*KeyCount> staged_{};
	keycore::DanceTable<DanceLimit> dance_{};
	Runtime runtime_;
	bool ready_=false;
	std::size_t danceCount() const{ return current_.danceCount(); }
	bool exportDanceImage(const keycore::DynamicKeymap& map,std::uint8_t* bytes,std::size_t n) const{
		return current_.exportDanceImage(map,bytes,n);
	}
	bool matchesDanceImage(const keycore::DynamicKeymap& map,const std::uint8_t* bytes,std::size_t n) const{
		return current_.table_.matchesCaptured(map,AuthBoardId,bytes,n);
	}
public:
	explicit HistoryMapping(RamMapping& current):current_(current),runtime_(*this,current.dynamic_){}
	HistoryMapping(const HistoryMapping&)=delete;
	HistoryMapping& operator=(const HistoryMapping&)=delete;
	bool idle() const{ return current_.idle() && !current_.feature_.active(); }
	Codec codec() const{ return Codec(current_.dynamic_); }
	bool capture(Legacy& scratch,Image& out) const{
		return idle() && runtime_.capture(scratch,out);
	}
	// 内部で生成した確定候補との比較専用。
	bool matches(const Image& captured) const{ return idle() && runtime_.matchesCaptured(captured); }
	bool stage(const Image& image){
		ready_=false;
		Codec::View v{};
		keycore::DynamicKeymap next(staged_.data(),KeyCount,Layers);
		if(!idle() || !codec().view(AuthBoardId,image.data(),image.size(),v) ||
			!keycore::loadKeymap(next,AuthBoardId,v.keymap,v.keymapSize) ||
			!dance_.apply(next,AuthBoardId,v.dance,v.danceSize,true,true)){ return false; }
		ready_=true;
		return true;
	}
	void discard(){ ready_=false; }
	// 呼出し元は起動前または入力を止めた確定直後に限り、同一タスクから反映する。
	bool install(){
		if(!ready_){ return false; }
		discard();
		if(!idle()){ return false; }
		current_.reset();
		std::copy(staged_.begin(),staged_.end(),current_.actions_);
		current_.table_=dance_;
		return true;
	}
};
static_assert(HistoryMapping::Image{}.size()==1952 && HistoryMapping::Legacy{}.size()==896,"FG16 configuration geometry");
}
