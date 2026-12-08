#pragma once
#include "hid_output.hpp"
namespace keycore {
enum class OathHidOrigin : std::uint8_t { Physical, Manager };
// 生成時の認可・選択・接続を配送終了まで固定する。すべて信頼済み内部層から取得する。
struct OathHidScope {
	OathHidOrigin origin=OathHidOrigin::Physical;
	std::uint64_t id=0,usb=0,lease=0,fido=0,binding=0,channel=0;
	std::uint32_t generation=0,owner=0;
	unsigned layer=0;
	std::uint64_t freshLease=0,freshAt=0;
	bool valid() const{
		if(!id || !usb || !lease || !fido || !generation){ return false; }
		if(origin==OathHidOrigin::Physical){ return binding && layer<32 && ((!freshLease && !freshAt && !channel && !owner) || (freshLease && channel && owner)); }
		return origin==OathHidOrigin::Manager && !binding && channel && owner && !layer && !freshLease && !freshAt;
	}
};
// HOTPは保存確定済みのコードのみ、TOTPは生成ステップを配送中も検査する。
// Live(scope)とCurrent(period,counter)は毎回の内部状態を検査する。許可の新規発行は行わない。
template<class Port> class OathHidDelivery {
	Port& port_;
	OathHidSender<Port> sender_;
	OathHidScope scope_{};
	std::uint16_t period_=0;
	std::uint64_t counter_=0;
	void clear(){ scope_={}; period_=0; counter_=0; }
public:
	explicit OathHidDelivery(Port& port):port_(port),sender_(port){}
	OathHidDelivery(const OathHidDelivery&)=delete;
	OathHidDelivery& operator=(const OathHidDelivery&)=delete;
	bool blocked() const{ return port_.blocked(); }
	OathHidResult result() const{ return sender_.result(); }
	void cancel(){ sender_.cancel(); clear(); }
	// startは送信を予約するだけで、実際の出力は周期tickで行う。失敗時は再生成・再送しない。
	template<class Live,class Current> bool start(const OathHidScope& scope,std::uint64_t now,const std::uint8_t* digits,std::size_t count,std::uint16_t period,std::uint64_t counter,Live live,Current current){
		if(blocked() || !scope.valid() || (period && (period<15 || period>120))){ return false; }
		const auto guard=[&](){ return live(scope) && (!period || current(period,counter)); };
		if(!sender_.start(scope.usb,now,digits,count,guard)){ return false; }
		scope_=scope; period_=period; counter_=counter; return true;
	}
	template<class Live,class Current,class CanPress> OathHidResult tick(std::uint64_t now,Live live,Current current,CanPress canPress){
		const auto guard=[&](){ return scope_.valid() && live(scope_) && (!period_ || current(period_,counter_)); };
		const auto result=sender_.tick(now,guard,canPress);
		if(result!=OathHidResult::Pending){ clear(); }
		port_.pollDrain(); return result;
	}
	template<class Live,class Current> OathHidResult tick(std::uint64_t now,Live live,Current current){ return tick(now,live,current,[](){ return true; }); }
};
}
