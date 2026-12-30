#pragma once
#include "element_steps.hpp"

namespace {
// 鍵削除が確定した台帳を引継ぎ、毎回開き直す。試験用の監視元が外部の廃止確認を模擬する。
Se050Registration successor(){
	Se050Registration r;
	r.identity=profile().identity; r.version=profile().version;
	++r.identity.principal; ++r.identity.epoch;
	return r;
}
template<class Port,class Random>
[[gnu::noinline]] bool changeStep(unsigned step,DeviceKeys& keys,ElementChannel& remote,const Byte* input,
		const Se050Registration& old,const Se050Registration& next,Port& port,Random& rng){
	const auto scope=elementScope(input);
	Nonces nonce;
	Protection auth(keys,scope,nonce);
	const auto& expected=step<2?old:next;
	auto& reg=*new(registryArea) Registry(registryFlash,auth,remote,scope,{{Byte(19+step)}},expected.identity);
	struct Cleanup { Registry& r; ~Cleanup(){ r.~Registry(); } } cleanup{reg};
	const ElementChange phases[]={ElementChange::Active,ElementChange::Proving,ElementChange::Retiring,ElementChange::Active};
	if(step>3 || remote.head.revision!=5+step || !reg.open() || reg.phase()!=phases[step]){ return false; }
	auto permit=[&](ElementStep s,const auto& a,const auto& b){
		return a==old && b==next && ((step==0 && s==ElementStep::Prepare) ||
			(step==1 && s==ElementStep::Activate) || (step==2 && s==ElementStep::Finish));
	};
	Se050T1Element<Port> access(port);
	std::uint32_t id=0;
	if(step==0){ return reg.prepareReplacement(next,permit); }
	if(step<3){
		return !reg.nextObject(id) && !id && reg.advance(step==1?ElementStep::Activate:ElementStep::Finish,access,permit,rng);
	}
	Control monitor{next,true};
	auto verify=[&](auto& driver){
		Se050Capacity capacity;
		return driver.probe(capacity) && capacity.bytes && reg.nextObject(id) && id==credential().object+1;
	};
	return reg.evaluate(access,monitor,rng,verify);
}
}
