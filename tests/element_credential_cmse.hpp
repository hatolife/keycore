#pragma once
#include "element_assertion_cmse.hpp"
#include "credential_session.hpp"

namespace {
// 1試行分のホスト乱数を保護側でだけ消費する。ID用2件と独立したセッション3件。
struct CreationRandom {
	static constexpr unsigned Size=32+12+24*3;
	const Byte* values;
	unsigned used=0;
	bool fail=false;
	bool operator()(Byte* out,std::size_t n){
		CHECK(used<Size && n==(used==0?32u:used==32?12u:24u));
		if(fail){ return false; }
		std::copy_n(values+used,n,out);
		used+=n;
		return true;
	}
};

template<class Port> struct RegistrationFlow {
	using Bus=Se050T1Element<Port>;
	using Driver=ApprovedElement<Registry,Bus,Control,CreationRandom>;
	using Make=CredentialAuthority<Driver,Registry,Count,Sensor,CreationRandom>;
	using Get=AssertionAuthority<Driver,Registry,Count,Sensor>;
	Bus bus;
	CreationRandom random;
	Driver driver;
	Sensor sensor;
	CounterPeer peer;
	Count count;
	Make make;
	Get get;
	RegistrationFlow(Provision& p,Registry& ledger,Port& port,const Byte* bytes,Message request)
		:bus(port),random{bytes},driver(ledger,bus,p.control,random),sensor(p.scope,request.digest(),1,true),
		peer{countScope<Count>(p.scope)},count(p.keys,peer,peer.scope,{{3}}),
		make(driver,ledger,count,sensor,p.keys,random,hold,localMask),get(driver,ledger,count,sensor,hold,localMask){}
	[[gnu::noinline]] Word begin(Message request,unsigned trial){
		CHECK(count.enroll([](){ return true; }));
		CredentialVerification proof;
		request.authorize(proof,sensor.op,1);
		if(trial==2){ proof.token.data()[0]^=1; }
		if(trial==3){ proof.permissions=2; }
		if(trial==4){ ++proof.operation.channel; }
		if(trial==5){ ++sensor.op.command[1]; }
		const auto ticket=make.begin(request.data(),request.size(),proof);
		CHECK(!vault_data_detail::nonzero(proof.token.data(),32));
		return ticket;
	}
	[[gnu::noinline]] bool authorize(Message request,AssertionPacket& packet){
		sensor=Sensor(peer.scope,request.digest(),2,true);
		Verification proof;
		request.authorize(proof,sensor.op,2);
		const auto ok=get.prepare(request.data(),request.size(),&proof,packet);
		CHECK(!vault_data_detail::nonzero(proof.token.data(),32));
		return ok;
	}
};
}
