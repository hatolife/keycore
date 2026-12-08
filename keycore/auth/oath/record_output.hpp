#pragma once
#include "access.hpp"
#include "clock.hpp"
#include "record.hpp"
namespace keycore {
// 配送時のTOTP有効性確認に使う内部情報。HOTPはperiod=0とする。
struct OathCodeWindow { std::uint16_t period=0; std::uint64_t counter=0; };
// 認証済み保存庫と共通取得制御を結合する。製品のHTTP/HID入口ではない。
// Store::withRecordは固定IDの認証済み平文を排他内で一度だけ借用し、callbackの結果を返す。
// Store::advanceは同じ排他・ID・保存世代・旧カウンターを照合して原子的永続化し、確定時だけ成功を返す。
// Calculateは既存HMAC等の内部実装、Liveは現在の解除/接続/選択世代を検査する信頼済み処理とする。
class OathRecordOutput {
	OathOutputGate gate_;
public:
	template<class Store,class Grant,class Live,class Calculate> bool get(Store& store,OathClock& clock,std::uint64_t id,OathOutput output,const OathOutputPolicy& policy,std::uint64_t now,Grant grant,Live live,Calculate calculate,std::uint32_t& code,unsigned& digits,OathCodeWindow* window=nullptr){
		OathCodeWindow validity{}; unsigned length=0; std::uint32_t result=0; OathCodeCleanup cleanup(result);
		OathEvidence recordEvidence{};
		const auto consume=[&](std::uint64_t selected,OathOutput mode,OathEvidence& evidence){
			if(!grant(selected,mode,evidence)){ return false; } recordEvidence=evidence; return true;
		};
		const bool ok=gate_.get(id,output,policy,now,consume,live,[&](std::uint64_t selected,std::uint32_t& candidate){
			bool called=false,verified=false;
			const bool read=store.withRecord(selected,[&](const std::uint8_t* data,std::size_t size,std::uint64_t generation){
				if(called){ verified=false; return false; } called=true;
				OathRecordView v;
				if(!generation || !live(selected,output) || !viewOathRecord(data,size,v,true) || !oathSelected(v.kind) || !v.policy.allows(output,recordEvidence)){ return false; }
				auto counter=v.counter;
				if(v.kind==OathKind::Totp){ if(!clock.readCounter(now,v.period,counter)){ return false; } }
				else if(counter==UINT64_MAX){ return false; }
				const auto count=v.digits; const auto kind=v.kind;
				if(!calculate(v.hash,v.seed,v.seedSize,counter,count,candidate) || candidate>=(count==6?1000000u:100000000u) || !live(selected,output)){ return false; }
				if(kind==OathKind::Hotp && !store.advance(selected,generation,counter,counter+1)){ return false; }
				validity={v.period,counter}; length=count; verified=true; return true;
			});
			return read && verified;
		},result);
		if(!ok){ return false; }
		code=result; digits=length; if(window){ *window=validity; } return true;
	}
};
}
