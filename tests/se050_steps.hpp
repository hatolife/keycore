#pragma once
#include "se050_requests.hpp"
#include "../keycore/platform/rp2350/se050_t1_element.hpp"

namespace {
__attribute__((noinline)) bool exercise(Se050P256<Se050AesSession>& driver,Authority& authority){
	Se050Capacity capacity;
	if(!driver.probe(capacity)){ CHECK(!capacity.bytes); return false; }
	CHECK(capacity.saturated && capacity.bytes==0x7fff);
	FidoElement<Se050P256<Se050AesSession>,Authority> service(driver,authority,{PresenceMode::Key,1,0},1);
	ElementOutput out;
	auto approve=[&](){
		for(unsigned k:{0,0,1,1,0,0}){
			authority.sample.now+=20; authority.sample.keys=k;
			auto result=service.poll(out);
			if(result!=R::Waiting){
				if(result==R::Denied || result==R::Fault){ CHECK(clear(out)); }
				return result;
			}
			CHECK(clear(out));
		}
		return R::Waiting;
	};
	CHECK(service.beginGenerate(credential(),1000));
	if(approve()!=R::Created){ return false; }
	authority.registered=out.created;
	authority.expected=ElementOperation::Assert;
	CHECK(service.beginAssertion(authority.registered,data(),client(),1000));
	if(approve()!=R::Signed){ return false; }
	ElementEs256Verifier verify;
	CHECK(verify.load(authority.registered.point) && verify.verify(digest(),out.signature));
	authority.expected=ElementOperation::Delete;
	CHECK(service.beginDelete(authority.registered,1000));
	if(approve()!=R::Deleted){ return false; }
	CHECK(clear(out));
	return true;
}
}
