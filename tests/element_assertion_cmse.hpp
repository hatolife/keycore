#pragma once
#include "element_cmse.hpp"
#include "assertion_session.hpp"

namespace {
// 台帳とは別の試験用正本。試験時の通信断と確定結果不明を作る。
struct CounterPeer {
	AnchorScope scope{};
	OwnerAnchor head{};
	bool fail=false,lost=false;
	Word calls=0;
	bool read(const AnchorRequest& q,AnchorReceipt& answer){
		CHECK(q.scope==scope && q.operation==AnchorOperation::Read);
		answer={q,head.revision?AnchorState::Active:AnchorState::Virgin,AnchorStatus::Read,head,100u-head.revision};
		return true;
	}
	template<class Guard> bool replace(const AnchorRequest& q,Guard check,AnchorReceipt& answer){
		CHECK(q.scope==scope && q.operation==AnchorOperation::Replace && q.before==head && q.after.revision==head.revision+1);
		++calls;
		if(fail || !check()){ return false; }
		head=q.after;
		answer={q,AnchorState::Active,AnchorStatus::Saved,head,100u-head.revision};
		return !lost;
	}
};
using Count=AssertionCounter<CounterPeer>;
template<class Port> struct Authorized {
	using Bus=Se050T1Element<Port>;
	using Driver=ApprovedElement<Registry,Bus,Control,FixtureRandom>;
	using Service=AssertionAuthority<Driver,Registry,Count,Sensor>;
	Bus bus;
	FixtureRandom random;
	Driver driver;
	Sensor sensor;
	CounterPeer peer;
	Count count;
	Service service;
	Authorized(Provision& p,Registry& ledger,Port& port,const Byte* bytes,Requests req)
		:bus(port),random{bytes},driver(ledger,bus,p.control,random),sensor(p.scope,req,1,true),
		peer{countScope<Count>(p.scope)},count(p.keys,peer,peer.scope,{{3}}),
		service(driver,ledger,count,sensor,hold,localMask){}
	[[gnu::noinline]] bool prepare(Requests req,unsigned trial){
		CHECK(count.enroll([](){ return true; }));
		peer.fail=trial==5;
		peer.lost=trial==6;
		Verification proof;
		req.verify(proof,sensor.op);
		if(trial==7){ proof.token.data()[0]^=1; }
		if(trial==8){ ++proof.operation.channel; }
		AssertionPacket packet;
		const bool open=service.prepare(req.packet(true),req.length(true),&proof,packet);
		CHECK(std::all_of(proof.token.data(),proof.token.data()+32,[](Byte b){ return !b; }));
		CHECK(packet==(open?req.expected(true,1):AssertionPacket{}));
		return open;
	}
};
}
