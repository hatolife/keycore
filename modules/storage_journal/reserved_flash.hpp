#pragma once
#include <rp2040_layout.hpp>
#include <array>
#include <algorithm>
namespace keycore {
enum class FlashEnter { Acquired, Busy, Fault };
enum class FlashRun { Ok, Busy, Invalid, Failed, Fault };
// Portはcore 0の外側タスクからのみ利用する。enterは上流共有mutex・空の認証キャッシュ・core 1の停止を保証する。
// Acquired以外では排他を保持しない。Faultまたはleave失敗時の上流側の安全な停止はPortの責務とする。
template<class Port> class ReservedFlash {
	Port& port_;
	const std::size_t required_;
	FlashLayout layout_{};
	std::array<std::uint8_t,256> page_{};
	bool active_=false, failed_=false, fault_=false;
	bool fail(){ failed_=true; return false; }
	bool range(unsigned slot,std::size_t off,std::size_t n) const{ return active_ && !failed_ && slot<2 && n && off<=required_ && n<=required_-off; }
	bool finish(){ active_=false; layout_={}; if(!port_.leave()){ fault_=true; } return !fault_; }
	struct Lease {
		ReservedFlash& owner;
		~Lease(){ if(owner.active_){ owner.finish(); } }
	};
public:
	ReservedFlash(Port& port,std::size_t required):port_(port),required_(required){}
	ReservedFlash(const ReservedFlash&)=delete;
	ReservedFlash& operator=(const ReservedFlash&)=delete;
	bool faulted() const{ return fault_; }
	// 1回のジャーナル処理全体を排他区間に置き、途中の失敗を成功扱いしない。
	template<class Operation> FlashRun run(Operation operation){
		if(fault_){ return FlashRun::Fault; }
		if(active_){ fail(); return FlashRun::Busy; }
		if(!port_.onCore0()){ return FlashRun::Invalid; }
		switch(port_.enter()){
		case FlashEnter::Busy: return FlashRun::Busy;
		case FlashEnter::Fault: fault_=true; return FlashRun::Fault;
		case FlashEnter::Acquired: break;
		default: fault_=true; return FlashRun::Fault;
		}
		active_=true; failed_=false; Lease lease{*this};
		if(!rp2040ReservedLayout(port_.evidence(),required_,layout_)){ if(!finish()){ return FlashRun::Fault; } return FlashRun::Invalid; }
		const bool ok=operation(*this) && !failed_;
		if(!finish()){ return FlashRun::Fault; }
		if(!ok){ return FlashRun::Failed; } return FlashRun::Ok;
	}
	bool read(unsigned slot,std::size_t off,std::uint8_t* out,std::size_t n){
		if(!out || !range(slot,off,n)){ return fail(); }
		if(!port_.read(layout_.slots[slot].begin+off,out,n)){ return fail(); } return true;
	}
	bool erase(unsigned slot){
		if(!range(slot,0,required_)){ return fail(); }
		const auto r=layout_.slots[slot];
		if(!port_.erase(r.begin,r.end-r.begin)){ return fail(); }
		for(auto off=r.begin;off<r.end;off+=page_.size()){
			if(!port_.read(off,page_.data(),page_.size()) || !std::all_of(page_.begin(),page_.end(),[](std::uint8_t v){ return v==0xff; })){ return fail(); }
		} return true;
	}
	bool program(unsigned slot,std::size_t off,const std::uint8_t* in,std::size_t n){
		if(!in || !range(slot,off,n) || n!=page_.size() || off%page_.size()){ return fail(); }
		const auto address=layout_.slots[slot].begin+off;
		if(!port_.read(address,page_.data(),n) || !std::all_of(page_.begin(),page_.end(),[](std::uint8_t v){ return v==0xff; })){ return fail(); }
		if(!port_.program(address,in,n) || !port_.read(address,page_.data(),n) || !std::equal(page_.begin(),page_.end(),in)){ return fail(); } return true;
	}
};
}
