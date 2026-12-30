#pragma once
#include "element_store.hpp"
#include "../keycore/platform/rp2350/assertion_gateway.hpp"
#include <new>

namespace {
// 模擬Flashと保護された台帳を試験の固定領域に置き、呼出しスタックとは分けて計測する。
ElementFlash registryFlash;
alignas(Registry) Byte registryArea[sizeof(Registry)];
using Guarded=RegisteredElement<Se050P256<Se050AesSession>,Registry>;
using Service=FidoElement<Guarded,Authority>;
using Gateway=AssertionGateway<Service,Registry>;
__attribute__((noinline)) bool assertion(Gateway& gateway,Authority& policy,AssertionPacket& packet,
		const ElementChannel& remote){
	const auto authData=data(); const auto hash=client();
	std::copy(policy.registered.key.credential.begin(),policy.registered.key.credential.end(),packet.begin()+3);
	std::copy(authData.begin(),authData.end(),packet.begin()+35);
	std::copy(hash.begin(),hash.end(),packet.begin()+72);
	const auto ticket=gateway.begin(packet);
	if(!ticket){ return false; }
	AssertionReply reply{};
	std::uint32_t status=1;
	for(unsigned k:{0,0,1,1,0,0}){
		CHECK(status==1 && reply==AssertionReply{});
		policy.sample.now+=20; policy.sample.keys=k;
		status=gateway.poll(ticket,reply);
		if(!status){ CHECK(reply==AssertionReply{}); return false; }
	}
	CHECK(status==2 && reply[0]>=8 && reply[0]<=72 && remote.head.revision==3);
	ElementSignature signature;
	signature.size=reply[0]; std::copy_n(reply.begin()+1,signature.size,signature.der.begin());
	ElementEs256Verifier verifier;
	CHECK(verifier.load(policy.registered.point) && verifier.verify(digest(),signature));
	CHECK(!gateway.poll(ticket,reply) && reply==AssertionReply{});
	return true;
}
__attribute__((noinline)) R approve(Service& service,Authority& policy,ElementOutput& out){
	for(unsigned k:{0,0,1,1,0,0}){
		policy.sample.now+=20; policy.sample.keys=k;
		auto r=service.poll(out);
		if(r!=R::Waiting){ return r; }
		CHECK(clear(out));
	}
	return R::Waiting;
}
__attribute__((noinline)) bool create(Service& service,Authority& policy){
	ElementOutput out;
	CHECK(service.beginGenerate(credential(),1000));
	if(approve(service,policy,out)!=R::Created){ CHECK(clear(out)); return false; }
	policy.registered=out.created;
	return true;
}
__attribute__((noinline)) bool exerciseRegistered(Se050P256<Se050AesSession>& channel,Authority& policy,
		Registry& reg,ElementChannel& remote){
	Se050Capacity capacity;
	if(!channel.probe(capacity)){ return false; }
	std::uint32_t id=0;
	CHECK(reg.nextObject(id) && id==credential().object);
	Guarded driver(channel,reg);
	Service service(driver,policy,{PresenceMode::Key,1,0},1);
	if(!create(service,policy)){ return false; }
	ElementOutput out;
	policy.expected=ElementOperation::Assert;
	Gateway gateway(service,reg);
	AssertionPacket packet{{1,1,0}};
	if(!assertion(gateway,policy,packet,remote)){ return false; }
	policy.expected=ElementOperation::Delete;
	CHECK(service.beginDelete(policy.registered,1000));
	if(approve(service,policy,out)!=R::Deleted){ CHECK(clear(out) && (remote.head.revision==3 || remote.head.revision==4)); return false; }
	CHECK(clear(out) && remote.head.revision==5 && !gateway.begin(packet));
	CHECK(reg.nextObject(id) && id==credential().object+1);
	return true;
}

// 製造登録時とは別の台帳インスタンスで開き、ローカルの転送用画像には依存しない。
template<class Port,class Rng>
bool useRegistered(DeviceKeys& keys,Control& control,const Se050Registration& record,const Byte* input,
		Se050T1Element<Port>& access,Authority& policy,Rng& rng,ElementChannel* saved=nullptr){
	const auto scope=elementScope(input);
	Nonces random;
	Protection auth(keys,scope,random);
	ElementChannel remote;
	struct Cleanup { Registry& r; ~Cleanup(){ r.~Registry(); } };
	{
		auto& reg=*new(registryArea) Registry(registryFlash,auth,remote,scope,{{17}},profile().identity);
		Cleanup cleanup{reg};
		if(!reg.enroll(record,[&](const Se050Registration& approved){ return control.current(approved); })){ return false; }
	}
	auto& reg=*new(registryArea) Registry(registryFlash,auth,remote,scope,{{18}},profile().identity);
	Cleanup cleanup{reg};
	if(!reg.open()){ return false; }
	auto visit=[&](auto& channel){
		return exerciseRegistered(channel,policy,reg,remote);
	};
	if(!reg.evaluate(access,control,rng,visit)){ return false; }
	if(saved){ *saved=remote; }
	return true;
}
}
