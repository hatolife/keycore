#pragma once
// 0092専用のゲスト試験。端末と保存先を別々のTLS端点・割当プールに置く。
// 保存先の状態だけを模擬し、実際の独立性や永続化を仮定しない。
#include "../../keycore/auth/transport/anchor_tls.hpp"

namespace {
const AnchorScope scope{{{1}},{{2}},1,7,AnchorPurpose::Attempts};
using Step=AnchorStep;
struct Lease {
	bool valid=true;
	bool operator()(const AnchorScope& s,const AnchorPeer&) const{ return valid && s==scope; }
};

// 試験器から事前に登録された指紋を使う。どの拒否後も同じ端点を再利用させない。
__attribute__((noinline)) void checkPolicy(mbedtls_ssl_context& ssl,Identity& identity,const AnchorPeer& pin){
	for(unsigned i=0;i<3;++i){
		auto enrolled=pin;
		auto expected=scope;
		Lease lease;
		if(i==0){ enrolled[31]^=1; }
		if(i==1){ expected.purpose=AnchorPurpose::Vault; }
		if(i==2){ lease.valid=false; }
		AnchorTls<Lease> tls(ssl,lease,scope,enrolled,identity.cert,identity.ca);
		REQUIRE(!tls.current(expected));
		lease.valid=true;
		REQUIRE(!tls.current(scope) && !tls.send({}));
	}
	report("anchor_rejections",3);
}
struct Responder {
	ManagerTlsMbedTls& tls;
	const AnchorPeer enrolled;
	Random& random;
	OwnerAnchor head{};
	AnchorId session{},ticket{};
	AnchorRequest pending{};
	Word sequence=0,frames=0;
	bool process(){
		AnchorPeer peer;
		REQUIRE(tls.clientFingerprint(peer) && peer==enrolled);
		AnchorFrame frame{};
		std::size_t n=0;
		REQUIRE(tls.read(frame.data(),frame.size(),n)==ManagerTlsResult::Ready && n==frame.size());
		AnchorMessage message;
		REQUIRE(AnchorWire::decode(frame.data(),n,message));
		auto& r=message.body.request;
		REQUIRE(r.scope==scope);
		if(!sequence){ REQUIRE(r.operation==AnchorOperation::Read && r.sequence==1); session=r.session; }
		REQUIRE(r.session==session);
		if(ticket==AnchorId{}){
			REQUIRE(message.step==Step::Request && r.sequence>sequence);
			sequence=r.sequence;
			if(r.operation==AnchorOperation::Read){
				message.step=Step::Receipt;
				message.body.status=AnchorStatus::Read;
			}else{
				REQUIRE(r.before==head && random(ticket.data(),ticket.size()));
				pending=r; message.challenge=ticket; message.step=Step::Challenge;
			}
		}else{
			REQUIRE(message.challenge==ticket && r==pending);
			if(message.step==Step::Permit){
				head=r.after;
				message.body.status=AnchorStatus::Saved;
			}else{
				REQUIRE(message.step==Step::Abort);
				message.body.status=AnchorStatus::Denied;
			}
			message.step=Step::Receipt; ticket={}; pending={};
		}
		if(message.step==Step::Receipt){
			message.body.state=head.revision?AnchorState::Active:AnchorState::Virgin;
			message.body.current=head; message.body.remaining=1000-head.revision;
		}
		REQUIRE(AnchorWire::encode(message,frame));
		++frames;
		return tls.write(frame.data(),frame.size(),n)==ManagerTlsResult::Ready && n==frame.size();
	}
};
struct Pipe {
	AnchorTls<Lease>& client;
	Responder& server;
	bool current(const AnchorScope& s){ ClientContext context; return client.current(s); }
	bool send(const AnchorFrame& frame){
		{ ClientContext context; if(!client.send(frame)){ return false; } }
		return server.process();
	}
	bool receive(AnchorFrame& frame){ ClientContext context; return client.receive(frame); }
};

__attribute__((noinline)) void transactions(Pipe& pipe,DeviceKeys& keys,const AnchorId& session){
	using Channel=AnchorChannel<Pipe>;
	using Store=IndependentAnchor<Channel>;
	using Journal=ManagerOwnerAnchoredLog<256,256,Flash,DeviceKeys::LogAuth,Store,8>;
	Flash flash;
	Channel channel(pipe,scope);
	Store anchor(channel,scope,session);
	DeviceKeys::LogAuth auth(keys,scope);
	Journal log(flash,auth,anchor);
	Journal::Payload a{},b{},out{};
	a.fill(1); b.fill(2);
	auto yes=[](){ return true; };
	REQUIRE(log.load(out)==OwnerLogState::Empty);
	REQUIRE(log.append(nullptr,a,yes)==OwnerLogWrite::Saved);
	REQUIRE(log.load(out)==OwnerLogState::Ready && out==a);
	OwnerAnchor denied=pipe.server.head;
	++denied.revision; denied.tag[0]^=1;
	unsigned checks=0;
	REQUIRE(anchor.replace(pipe.server.head,denied,[&](){ return ++checks==1; })==OwnerAnchorWrite::Denied);
	REQUIRE(checks==2 && pipe.server.head.revision==1);
	REQUIRE(log.append(&a,b,yes)==OwnerLogWrite::Saved && pipe.server.head.revision==2);
	REQUIRE(log.load(out)==OwnerLogState::Ready && out==b && pipe.server.ticket==AnchorId{});
	const auto frames=pipe.server.frames;
	// 進んだUTCで端末側が自分と相手の有効期限を検査し、保存先への送信前に停止する。
	utc+=7200;
	REQUIRE(log.load(out)==OwnerLogState::Fault && pipe.server.frames==frames);
	REQUIRE(!anchor.hasCommitCapacity());
	report("anchor_exchanges",frames);
	report("anchor_client_state",sizeof(channel)+sizeof(anchor)+sizeof(AnchorTls<Lease>));
	report("anchor_commits",pipe.server.head.revision);
}
}
