#pragma once
#include "ram_mapping.hpp"
#include "ram_permission.hpp"

namespace sss44 {
// USB、設定、認証承認、左右走査はコア0の同一タスクから直列に呼ぶ。
template<class Port> class RamKeyboard {
	template<class,class> friend class SettingsKeyboard;
	using State=keycore::SplitReleaseState;
	keycore::SplitBusMaster<Count,Port> bus_;
	Scanner scan_;
	RamMapping map_;
	RamPermission permission_;
	Keys local_{};
	keycore::ConfigPacket response_{};
	std::uint32_t generation_=0,sampled_=0,since_=0;
	bool online_=false,localReady_=false,remoteReady_=false;
	bool captured_=false,pending_=false;
	keycore::Debounce released_{};

	State remote(std::uint32_t now) const{
		return remoteReady_?bus_.remoteRawState(now):State::Unavailable;
	}
	void clear(){
		pending_=false; response_={}; map_.reset();
	}
	bool refresh(std::uint32_t now,bool online,std::uint32_t generation,bool authIdle){
		if(!valid(online,generation)){ lock(); return false; }
		const bool trusted=localReady_ && now-sampled_<=DebounceMs && authIdle && !keycore::presenceActive();
		const bool before=permission_.basic();
		permission_.poll(now,trusted);
		if(before && !permission_.basic()){ clear(); }
		return true;
	}
	bool quiet(std::uint32_t now,bool ready,bool strict) const{
		return ready && localReady_ && scan_.released() && map_.idle() &&
			(strict?remoteReady_ && bus_.remoteRawReleased(now):remote(now)!=State::Unavailable);
	}
	static bool zeros(const std::uint8_t* p,std::size_t start){
		for(std::size_t i=start;i<16;++i){ if(p[i]){ return false; } }
		return true;
	}
public:
	explicit RamKeyboard(Port& port,std::uint32_t sequence):bus_(port,Count,12,2,8,24,LinkMs,sequence,true,true){}
	bool configure(keycore::PresenceInput (*read)()){
		return keycore::configurePresence({{keycore::PresenceMode::Hold,ApprovalMask,1000},
			LocalMask,false,false,read});
	}
	bool valid(bool online,std::uint32_t generation) const{
		return online && online_ && generation && generation==generation_;
	}
	void lock(){ permission_.lock(); clear(); }
	keycore::PresenceInput input(std::uint32_t now,bool online,std::uint32_t generation) const{
		return {scan_.raw(ApprovalKey)?ApprovalMask:0,false,
			valid(online,generation) && localReady_ && now-sampled_<=DebounceMs,false};
	}
	template<class Pins> void step(Pins& pins,std::uint32_t now,bool online,std::uint32_t generation,
		bool authIdle,bool keyboardReady){
		if(generation_!=generation || online!=online_){
			generation_=generation; online_=online; since_=now;
			permission_.connect(generation); clear(); map_.usb(now);
			local_={}; localReady_=remoteReady_=captured_=false; released_={};
		}
		if(now-sampled_>DebounceMs){ lock(); }
		scan_.scan(pins,now); sampled_=now;
		const bool active=keycore::presenceActive();
		const bool raw=scan_.raw(ApprovalKey);
		released_.update(!raw,now,raw?0:DebounceMs);
		if(active){
			// 既に保留中のTap/HoldやDanceも承認待ちの間に確定させない。
			map_.cancel(ApprovalKey,1,now); local_[ApprovalKey]=false;
			if(!captured_ && map_.pending()){ map_.resync(); }
			captured_=true;
		}else if(released_.candidate && released_.stable && !scan_.keys()[ApprovalKey]){
			captured_=false;
		}
		bool lost=false;
		bus_.step(now,[&](keycore::Event e){
			if(e.cancel){ lost=true; return; }
			if(remoteReady_ && e.key>=Count && e.key<KeyCount){ map_.event(e); }
		});
		if(!valid(online,generation)){ lock(); return; }
		if(lost){
			map_.cancel(Count,Count,now); map_.resync();
			remoteReady_=false; lock();
		}
		if(!remoteReady_ && now-since_>=LinkMs && bus_.remoteRawReleased(now)){ remoteReady_=true; }
		if(!localReady_ && scan_.released()){ localReady_=true; }
		const bool trusted=localReady_ && authIdle && !active;
		const bool before=permission_.basic();
		auto mask=permission_.scan(scan_,now,trusted,remote(now)!=State::Unavailable && keyboardReady && map_.idle());
		if(before && !permission_.basic()){ clear(); }
		if(captured_){ mask|=1u<<ApprovalKey; }
		if(localReady_){
			for(std::size_t i=0;i<Count;++i){
				const bool down=scan_.keys()[i] && !(mask&(1u<<i));
				if(local_[i]==down){ continue; }
				local_[i]=down;
				map_.event({i,down,now});
			}
		}
		map_.tick(now);
		map_.poll(generation_,now,permission_.write(),quiet(now,keyboardReady,false));
	}
	// 正常なPoll待ちだけは未確定のバッファを維持する。実際の変更には直近の応答を要求する。
	bool mayApply() const{ return permission_.write() && scan_.released() && map_.idle(); }
	bool waiting(std::uint32_t now) const{ return mayApply() && remote(now)==State::Waiting; }
	void set(const std::uint8_t* data,std::size_t size,bool online,std::uint32_t generation,
		std::uint32_t now,bool authIdle,bool ready){
		if(!refresh(now,online,generation,authIdle)){ return; }
		if(!data || size!=16){ clear(); return; }
		const bool outstanding=pending_;
		const auto op=data[1];
		response_={}; response_[0]=1; response_[1]=op; response_[2]=data[2]; pending_=true;
		auto fail=[&](std::uint8_t status){ map_.reset(); response_[3]=status; };
		if(data[0]!=1){ fail(1); return; }
		if(data[3]){ fail(2); return; }
		if(op==18 && zeros(data,4)){ permission_.lock(); map_.reset(); return; }
		if(outstanding){ fail(5); return; }
		if(op==17){
			if(!zeros(data,4)){ fail(2); return; }
			response_[4]=permission_.basic(); response_[5]=permission_.basic() && !permission_.write();
			response_[6]=permission_.write();
			keycore::imageWrite32(response_.data()+8,permission_.remaining(now)); return;
		}
		if(op==19){
			if(data[4]>1 || !zeros(data,5)){ fail(2); return; }
			const auto& spec=data[4]?Edit:Entry;
			keycore::imageWrite32(response_.data()+4,spec.keys);
			keycore::write16(response_.data()+8,static_cast<std::uint16_t>(spec.holdMs));
			keycore::write16(response_.data()+10,static_cast<std::uint16_t>(spec.chordMs));
			response_[12]=static_cast<std::uint8_t>(spec.kind); response_[13]=data[4]; return;
		}
		if(op==18){ fail(2); return; }
		if(!op || op==9 || op==10 || op>16){ fail(3); return; }
		if((op==2 || op==11 || op==12) && !permission_.read()){ fail(4); return; }
		keycore::ConfigPacket request{};
		std::copy_n(data,size,request.begin());
		const bool strict=op==1 || op==3 || op==7 || op==15;
		const bool idle=authIdle && !keycore::presenceActive() && quiet(now,ready,strict);
		if(!map_.exchange(request,response_,generation,now,permission_.write(),idle)){ clear(); }
	}
	std::size_t get(std::uint8_t* data,std::size_t size,bool online,std::uint32_t generation,
		std::uint32_t now,bool authIdle){
		if(!refresh(now,online,generation,authIdle) || !pending_){ return 0; }
		if(!data || size<response_.size()){ clear(); return 0; }
		std::copy(response_.begin(),response_.end(),data); response_={}; pending_=false;
		return response_.size();
	}
	const keycore::Report* pending() const{ return online_?map_.pending():nullptr; }
	void accepted(){ map_.accepted(); }
	void complete(const std::uint8_t* data,std::size_t n){ map_.complete(data,n); }
	void retry(){ map_.retry(); }
	keycore::Report current() const{ return map_.current(); }
};
}
