#pragma once
#include "slave.hpp"
#include <layer_tap.hpp>
#include <keyboard_hid.hpp>
namespace ss44 {
class Master {
	struct Resolve { Master* self; keycore::Action operator()(std::size_t i) const{ return self->layers_.resolve(i); } };
	struct Emit { Master* self; void operator()(keycore::Action a,bool down) const{ self->layers_.hold(a.layer,down); self->hid_.apply(a,down); self->reports_.push(self->hid_.report()); } };
	std::array<keycore::Debounce,KeysPerSide> debounce_{};
	keycore::Matrix matrix_{MatrixMap.data(),debounce_.data(),Rows,Cols,KeysPerSide};
	std::array<keycore::TapState,KeyCount> states_{};
	keycore::LayerMap layers_;
	keycore::Hid hid_;
	keycore::ReportQueue reports_;
	keycore::TapHold<Resolve,Emit> engine_;
	keycore::SplitMaster<KeysPerSide> link_;
	ScanQuiet quiet_;
public:
	Master(const std::array<keycore::Action,KeyCount*Layers>& map,std::uint32_t tappingTerm,std::uint32_t replyTimeout,std::uint32_t linkTimeout):layers_(map.data(),KeyCount,Layers),engine_(states_.data(),KeyCount,tappingTerm,Resolve{this},Emit{this}),link_(KeysPerSide,replyTimeout,linkTimeout){}
	Master(const Master&)=delete;
	Master& operator=(const Master&)=delete;
	template<class Select,class Read,class End> void scan(std::uint32_t now,std::uint32_t delay,Select select,Read read,End end){
		matrix_.scan(now,delay,select,read,end,[&](keycore::Event e){ engine_.event(e); });
		quiet_.sample(now,delay,debounce_);
	}
	bool poll(std::uint32_t now,Frame& request){ return link_.poll(now,request); }
	bool receive(const Frame& frame,std::uint32_t now){ return link_.receive(frame,now,[&](keycore::Event e){ engine_.event(e); }); }
	void remote(keycore::Event e){ if(e.key>=KeysPerSide && e.key<KeyCount){ engine_.event(e); } }
	void tick(std::uint32_t now){ link_.tick(now,[&](keycore::Event e){ engine_.event(e); }); engine_.tick(now); }
	// 左側の生入力・デバウンス・両側のキー処理・未送信レポートを検査する。
	// 右側の状態鮮度とUSB IN完了は呼出し側が保証する。設定許可そのものではない。
	bool inputsReleased(std::uint32_t now,bool remoteReleased) const{
		if(!quiet_.released(now) || !remoteReleased || reports_.front() || !(hid_.report()==keycore::Report{})){ return false; }
		for(const auto& state:states_){ if(state.down || state.held){ return false; } }
		return true;
	}
	keycore::Report report() const{ return hid_.report(); }
	keycore::ReportQueue& reports(){ return reports_; }
};
}
