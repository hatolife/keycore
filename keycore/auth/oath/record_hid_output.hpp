#pragma once
#include "record_output.hpp"
#include "format.hpp"
#include "hid_delivery.hpp"
namespace keycore {
// 表示・コピーと同じOathRecordOutputを使用する。新たな取得ゲートを作らない。
// 呼出し元は保存庫の鍵借用と共有書込み排他を維持し、物理証拠を一度だけ消費する。
// liveは同じscopeを照合し、deliveryの周期処理でも同じ条件を検査する。
template<class Store,class Delivery,class Clock,class Grant,class Live,class Calculate> bool queueOathHid(OathRecordOutput& output,OathClock& time,Store& store,Delivery& delivery,const OathHidScope& scope,OathOutputPolicy policy,Clock now,Grant grant,Live live,Calculate calculate){
	if(!scope.valid() || delivery.blocked() || !live(scope)){ return false; }
	OathOutput mode=OathOutput::PhysicalHid;
	policy.physical=true;
	if(scope.origin==OathHidOrigin::Manager){ mode=OathOutput::ManagerHid; policy.freshAuth=true; }
	const auto alive=[&](std::uint64_t id,OathOutput selected){ return id==scope.id && selected==mode && live(scope) && !delivery.blocked(); };
	std::uint32_t code=0; OathCodeCleanup cleanup(code); unsigned digits=0; OathCodeWindow window{};
	if(!output.get(store,time,scope.id,mode,policy,now(),grant,alive,calculate,code,digits,&window)){ return false; }
	struct Buffer { std::array<std::uint8_t,8> bytes{}; ~Buffer(){ volatile std::uint8_t* p=bytes.data(); for(std::size_t i=0;i<bytes.size();++i){ p[i]=0; } } } buffer;
	if(!formatOathCode(code,digits,buffer.bytes.data(),digits) || !alive(scope.id,mode)){ return false; }
	const auto current=[&](std::uint16_t period,std::uint64_t expected){ std::uint64_t actual=0; return time.readCounter(now(),period,actual) && actual==expected; };
	// ここより前にHOTP保存は確定済み。配送失敗時にもカウンターを巻き戻さない。
	return delivery.start(scope,now(),buffer.bytes.data(),digits,window.period,window.counter,live,current);
}
}
