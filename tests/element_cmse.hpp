#pragma once
#include "element_store.hpp"
#include "../keycore/auth/element/approved_element.hpp"
#include "../keycore/platform/rp2350/assertion_gateway.hpp"
#include <new>

namespace {
using namespace keycore::rp2350;
// 1回分のホスト試験で作った保護通信をAN505で照合するための入力。実機には使用しない。
struct FixtureRandom {
	const Byte* bytes;
	bool used=false;
	bool operator()(Byte* out,std::size_t n){
		CHECK(!used && n==24);
		used=true;
		std::copy_n(bytes,n,out);
		return true;
	}
};
struct Provision {
	DeviceKeys keys;
	Control control;
	Authority policy;
	AnchorScope scope{};
	Nonces nonce;
	ElementFlash flash;
	ElementChannel remote;
	alignas(Registry) Byte arena[sizeof(Registry)];
	bool start(const Byte* input){
		scope=elementScope(input);
		return startDevice(input,keys,control);
	}
};
struct Ledger {
	Protection auth;
	Registry& reg;
	Ledger(Provision& p,Byte session):auth(p.keys,p.scope,p.nonce),
		reg(*new(p.arena) Registry(p.flash,auth,p.remote,p.scope,{{session}},profile().identity)){}
	~Ledger(){ reg.~Registry(); }
	Ledger(const Ledger&)=delete;
};
template<class Port> struct Flow {
	using Bus=Se050T1Element<Port>;
	using Driver=ApprovedElement<Registry,Bus,Control,FixtureRandom>;
	using Service=FidoElement<Driver,Authority>;
	Bus bus;
	FixtureRandom random;
	Driver driver;
	Service service;
	AssertionGateway<Service,Registry> gateway;
	Flow(Provision& p,Registry& ledger,Port& port,const Byte* bytes)
		:bus(port),random{bytes},driver(ledger,bus,p.control,random),service(driver,p.policy,{PresenceMode::Key,1,0},1),
		gateway(service,ledger){}
};
template<class Port>
[[gnu::noinline]] bool generate(Provision& p,Flow<Port>& flow){
	if(!flow.service.beginGenerate(p.policy.target,1000)){ return false; }
	ElementOutput out;
	unsigned steps=0;
	for(unsigned k:{0,0,1,1,0,0}){
		p.policy.sample.now+=20; p.policy.sample.keys=k;
		const auto result=flow.service.poll(out);
		if(++steps<6){
			if(result!=R::Waiting || !clear(out) || flow.random.used){ return false; }
		}else if(result!=R::Created || !(out.created.key==p.policy.target)){ return false; }
	}
	p.policy.registered=out.created;
	p.policy.expected=ElementOperation::Assert;
	return flow.random.used && p.remote.head.revision==3;
}
template<class Port>
[[gnu::noinline]] bool prepare(Provision& p,Port& port,const Byte* bytes){
	Ledger ledger(p,1);
	if(!ledger.reg.enroll(p.control.registration,[&](const auto& r){ return p.control.current(r); })){ return false; }
	Flow<Port> flow(p,ledger.reg,port,bytes);
	return generate(p,flow);
}
}
