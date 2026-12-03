#pragma once
#include "slave.hpp"
#include <layer_tap.hpp>
#include <keyboard_hid.hpp>
#ifdef SS44_LOCAL_CAPTURE_PREVIEW
#include "local_capture.hpp"
#endif
#ifdef SS44_TAP_DANCE_PREVIEW
#include <dance_pipeline.hpp>
#include <dance_table.hpp>
#endif
namespace ss44 {
#ifdef SS44_TAP_DANCE_PREVIEW
constexpr std::size_t DanceCapacity=32;
#endif
class Master {
	struct Resolve { Master* self; keycore::Action operator()(std::size_t i) const{ return self->layers_.resolve(i); } };
	struct Emit { Master* self; void operator()(keycore::Action a,bool down) const{ self->layers_.hold(a.layer,down); self->hid_.apply(a,down); self->reports_.push(self->hid_.report()); } };
	std::array<keycore::Debounce,KeysPerSide> debounce_{};
	keycore::Matrix matrix_{MatrixMap.data(),debounce_.data(),Rows,Cols,KeysPerSide};
	std::array<keycore::TapState,KeyCount> states_{};
	keycore::LayerMap layers_;
	keycore::Hid hid_;
	keycore::ReportQueue reports_;
#ifdef SS44_TAP_DANCE_PREVIEW
	const keycore::DanceBinding* bindings_;
	keycore::DanceTable<DanceCapacity> danceTable_;
	bool dynamicDance_=false;
	struct ResolveDance { Master* self; keycore::DanceBinding operator()(std::size_t i) const{ if(self->dynamicDance_){ return self->danceTable_.resolve(self->layers_,i); } if(self->bindings_){ return self->bindings_[i]; } return {}; } };
	std::array<keycore::DanceState,KeyCount> dancing_{};
	keycore::DancePipeline<Resolve,ResolveDance,Emit> engine_;
#else
	keycore::TapHold<Resolve,Emit> engine_;
#endif
	keycore::SplitMaster<KeysPerSide> link_;
	ScanQuiet quiet_;
#ifdef SS44_LOCAL_CAPTURE_PREVIEW
	LocalCapture<KeysPerSide> capture_;
	LocalPhysicalInput<KeysPerSide> physical_;
#endif
public:
#ifdef SS44_TAP_DANCE_PREVIEW
	Master(const std::array<keycore::Action,KeyCount*Layers>& map,std::uint32_t tappingTerm,std::uint32_t replyTimeout,std::uint32_t linkTimeout,const keycore::DanceBinding* bindings=nullptr,std::uint32_t danceTerm=175):layers_(map.data(),KeyCount,Layers),bindings_(bindings),engine_(states_.data(),dancing_.data(),KeyCount,tappingTerm,danceTerm,Resolve{this},ResolveDance{this},Emit{this}),link_(KeysPerSide,replyTimeout,linkTimeout,0,false,true){}
#else
	Master(const std::array<keycore::Action,KeyCount*Layers>& map,std::uint32_t tappingTerm,std::uint32_t replyTimeout,std::uint32_t linkTimeout):layers_(map.data(),KeyCount,Layers),engine_(states_.data(),KeyCount,tappingTerm,Resolve{this},Emit{this}),link_(KeysPerSide,replyTimeout,linkTimeout){}
#endif
	Master(const Master&)=delete;
	Master& operator=(const Master&)=delete;
#ifdef SS44_TAP_DANCE_PREVIEW
	// 信頼済みの設定処理からのみ呼び出し、許可・入力停止を同時に検査する。
	std::size_t danceCount() const{ return danceTable_.count(); }
	bool exportDanceImage(const keycore::DynamicKeymap& map,std::uint8_t* image,std::size_t size) const{
		if(map.keys()!=KeyCount || map.layers()!=Layers || (bindings_ && !dynamicDance_)){ return false; }
		return danceTable_.save(map,BoardId,image,size);
	}
	bool applyDanceImage(const keycore::DynamicKeymap& map,const std::uint8_t* image,std::size_t size,std::uint32_t now,bool allowed,bool remoteReleased){
		if(map.keys()!=KeyCount || map.layers()!=Layers || !danceTable_.apply(map,BoardId,image,size,allowed,inputsReleased(now,remoteReleased))){ return false; }
		dynamicDance_=true; return true;
	}
#endif
	template<class Select,class Read,class End> void scan(std::uint32_t now,std::uint32_t delay,Select select,Read read,End end){
#ifdef SS44_TAP_DANCE_PREVIEW
		link_.tick(now,[&](keycore::Event e){ engine_.event(e); });
#endif
#ifdef SS44_LOCAL_CAPTURE_PREVIEW
		capture_.begin(now);
		matrix_.scan(now,delay,select,read,end,[&](keycore::Event e){ if(capture_.forward(e)){ engine_.event(e); } });
		physical_.capture(now,debounce_);
		LocalPhysicalSample sample;
		if(!physical_.take(sample) || !capture_.finish(sample)){ physical_.reset(); }
		else{ physical_.capture(now,debounce_); }
#else
		matrix_.scan(now,delay,select,read,end,[&](keycore::Event e){ engine_.event(e); });
#endif
		quiet_.sample(now,delay,debounce_);
	}
#ifdef SS44_LOCAL_CAPTURE_PREVIEW
	// 信頼済みの承認待ち制御からのみ指定する。0は新規捕捉の停止とし、捕捉済みキーの解放は継続して消費する。
	void requestLocalCapture(std::uint32_t mask){ physical_.reset(); capture_.request(mask); }
	// 左側の実走査が完了した直後にだけ取得し、承認処理へ渡す。
	bool takeLocalPhysical(std::uint32_t now,LocalPhysicalSample& out){
		out={}; LocalPhysicalSample candidate;
		if(!physical_.take(candidate) || now-candidate.now>5u){ return false; }
		out=candidate; return true;
	}
#endif
	bool poll(std::uint32_t now,Frame& request){ return link_.poll(now,request); }
	bool receive(const Frame& frame,std::uint32_t now){ return link_.receive(frame,now,[&](keycore::Event e){ engine_.event(e); }); }
	void remote(keycore::Event e){ if(e.key>=KeysPerSide && e.key<KeyCount){ engine_.event(e); } }
	void tick(std::uint32_t now){ link_.tick(now,[&](keycore::Event e){ engine_.event(e); }); engine_.tick(now); }
	// 左側の生入力・デバウンス・両側のキー処理・未送信レポートを検査する。
	// 右側の状態鮮度とUSB IN完了は呼出し側が保証する。設定許可そのものではない。
	bool inputsReleased(std::uint32_t now,bool remoteReleased) const{
		if(!quiet_.released(now) || !remoteReleased || reports_.front() || !(hid_.report()==keycore::Report{})){ return false; }
#ifdef SS44_TAP_DANCE_PREVIEW
		if(!engine_.idle()){ return false; }
#endif
		for(const auto& state:states_){ if(state.down || state.held){ return false; } }
		return true;
	}
	keycore::Report report() const{ return hid_.report(); }
	keycore::ReportQueue& reports(){ return reports_; }
};
}
