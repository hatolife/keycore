#pragma once
#include "../../auth/element/assertion_command.hpp"
#include "../../auth/secret/independent_anchor.hpp"

namespace keycore { namespace rp2350 {
// 0129。保護側の受信処理でのみ確定する。NSから受付番号・対象・時刻・UV方針を取得しない。
struct AssertionOperation {
	using Word=std::uint32_t;
	AnchorId device{},key{};
	Word generation=0,usb=0,channel=0,serial=0,start=0;
	ElementHash command{};
	bool requireUv=true;
	bool valid() const{
		return device!=AnchorId{} && key!=AnchorId{} && generation && usb && channel &&
			channel!=UINT32_MAX && serial && command!=ElementHash{};
	}
	bool received(const AssertionCommand& request) const{
		return valid() && request.ready() && request.command()==command;
	}
};
inline bool operator==(const AssertionOperation& a,const AssertionOperation& b){
	return a.device==b.device && a.key==b.key && a.generation==b.generation && a.usb==b.usb &&
		a.channel==b.channel && a.serial==b.serial && a.start==b.start && a.command==b.command &&
		a.requireUv==b.requireUv;
}

// Secure側の本人確認処理が発行した、1要求に限るプロトコル2の検証情報。
// PIN取得や試行数制限をここで代行しない。失敗時にもトークンを持ち越さない。
class AssertionVerification {
	using Word=std::uint32_t;
	bool used_=false;
public:
	AssertionOperation operation{};
	ElementHash rp{};
	SecretBuffer<32> token;
	Word issued=0,duration=0;
	std::uint8_t permissions=0;
	bool verified=false;
	AssertionVerification()=default;
	AssertionVerification(const AssertionVerification&)=delete;
	AssertionVerification& operator=(const AssertionVerification&)=delete;
	void discard(){ used_=true; token.clear(); }
	bool take(const AssertionCommand& request,const AssertionOperation& current,Word now){
		const bool ok=!used_ && verified && permissions==2 && operation.received(request) && operation==current &&
			request.withProof() && rp==request.rp() && now-current.start<30000 &&
			duration && duration<=30000 && now-issued<duration && request.authenticated(token);
		discard();
		return ok;
	}
};
}}
