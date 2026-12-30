#pragma once
#include "auth_keyboard.hpp"
#include <dance_feature.hpp>
#include <dance_pipeline.hpp>
#include <dance_table.hpp>

namespace sss44 {
// 0127専用。マップと動的な割当表を同じ走査タスクと設定HIDで使う。
constexpr std::size_t KeyCount=2*Count, Layers=5, DanceLimit=32;
class RamMapping {
	friend class HistoryMapping;
	keycore::Action actions_[Layers*KeyCount]{};
	keycore::DynamicKeymap dynamic_{actions_,KeyCount,Layers};
	keycore::LayerMap layers_{actions_,KeyCount,Layers};
	keycore::Hid hid_{};
	keycore::ReportQueue queue_{};
	keycore::TapState taps_[KeyCount]{};
	keycore::DanceState dances_[KeyCount]{};
	keycore::DanceTable<DanceLimit> table_{};
	struct Resolve {
		RamMapping* owner;
		keycore::Action operator()(std::size_t key) const{ return owner->layers_.resolve(key); }
	};
	struct ResolveDance {
		RamMapping* owner;
		keycore::DanceBinding operator()(std::size_t key) const{ return owner->table_.resolve(owner->layers_,key); }
	};
	struct Emit {
		RamMapping* owner;
		void operator()(keycore::Action action,bool down) const{
			owner->layers_.hold(action.layer,down);
			owner->hid_.apply(action,down);
			// 同じ走査で確定したタップも、押下と解放を別々に渡す。
			owner->queue_.push(owner->hid_.report());
		}
	};
	keycore::DancePipeline<Resolve,ResolveDance,Emit> engine_{
		taps_,dances_,KeyCount,200,200,Resolve{this},ResolveDance{this},Emit{this}};
	keycore::Configuration config_{dynamic_,AuthBoardId};
	keycore::KeymapTransaction<KeyCount*Layers> tx_{dynamic_,AuthBoardId,30000};
	keycore::DanceFeature<KeyCount*Layers,DanceLimit,RamMapping> feature_{
		config_,tx_,dynamic_,*this,AuthBoardId,30000};
	keycore::Report sent_{};
	bool inFlight_=false;
public:
	RamMapping(){
		for(std::size_t i=0;i<Layers*KeyCount;++i){
			actions_[i]=i<KeyCount?keycore::key(Usages[i]):keycore::transparent();
		}
	}
	RamMapping(const RamMapping&)=delete;
	RamMapping& operator=(const RamMapping&)=delete;
	void event(keycore::Event e){ engine_.event(e); }
	void cancel(std::size_t first,std::size_t count,std::uint32_t now){ engine_.cancelRange(first,count,now); }
	void tick(std::uint32_t now){ engine_.tick(now); }
	bool idle() const{
		return !inFlight_ && !queue_.front() && engine_.idle() && !layers_.activeLayer() && current()==keycore::Report{};
	}
	bool transferActive() const{ return feature_.active(); }
	void reset(){ feature_.reset(); }
	void usb(std::uint32_t now){
		reset(); engine_.cancelAll(now);
		inFlight_=false; queue_.push({}); queue_.resync();
	}
	keycore::Report current() const{ return hid_.report(); }
	const keycore::Report* pending() const{ return inFlight_?nullptr:queue_.front(); }
	void accepted(){
		if(const auto* r=pending()){ sent_=*r; inFlight_=true; queue_.pop(); }
	}
	void resync(){ queue_.resync(); }
	void retry(){ inFlight_=false; resync(); }
	void complete(const std::uint8_t* data,std::size_t n){
		if(!inFlight_ || !data || n!=8 || data[0]!=sent_.mods || data[1] ||
			!std::equal(sent_.keys.begin(),sent_.keys.end(),data+2)){ retry(); return; }
		inFlight_=false;
	}
	std::size_t danceCount() const{ return table_.count(); }
	bool exportDanceImage(const keycore::DynamicKeymap& map,std::uint8_t* data,std::size_t n) const{
		return table_.save(map,AuthBoardId,data,n);
	}
	bool applyDanceImage(const keycore::DynamicKeymap& map,const std::uint8_t* data,std::size_t n,
		std::uint32_t,bool allowed,bool released){
		return &map==&dynamic_ && table_.apply(map,AuthBoardId,data,n,allowed,released && idle());
	}
	void poll(std::uint32_t generation,std::uint32_t now,bool permitted,bool quiet){
		feature_.tick(generation,now,permitted,quiet && idle());
	}
	bool exchange(const keycore::ConfigPacket& request,keycore::ConfigPacket& response,
		std::uint32_t generation,std::uint32_t now,bool permitted,bool quiet){
		if(!feature_.set(request.data(),request.size(),generation,now,permitted,quiet && idle()) ||
			feature_.get(response.data(),response.size())!=response.size()){ reset(); return false; }
		return true;
	}
};
}
