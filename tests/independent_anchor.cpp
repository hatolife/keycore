#include "../keycore/auth/secret/independent_anchor.hpp"
#include <cstdlib>
#include <iostream>

namespace {
using namespace keycore;
using Write=OwnerAnchorWrite;
using Resolution=AnchorResolution;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
AnchorId id(unsigned n){ AnchorId value{}; value[0]=static_cast<std::uint8_t>(n); return value; }
const AnchorScope scope{id(1),id(2),4,8,AnchorPurpose::Owner};
const AnchorId session=id(3);
OwnerAnchor record(std::uint32_t revision,unsigned byte){
	OwnerAnchor a; a.revision=revision; a.tag.fill(static_cast<std::uint8_t>(byte)); return a;
}
const OwnerAnchor a=record(1,1), b=record(2,2), c=record(3,3);
bool allow(){ return true; }

// セッション認証後の応答を模擬する。応答自体を取り違えた場合も呼出し側で拒否する。
struct Channel {
	enum Fault { None, Stale, Device, Key, Generation, Object, Purpose, Session, Op, Sequence, Before, After,
		NoReply, Missing, NoAuth, Jump, SameVersion, Revoked, Exhausted, WrongState, Increased, NoFinalGuard,
		GuardTwice, BeforeCommit, AfterCommit, Failed, FakeSuccess, Unknown };
	Fault fault=None;
	OwnerAnchor current{};
	std::uint32_t remaining=12, reads=0, writes=0;
	AnchorReceipt previous{};
	bool reply(const AnchorRequest& req,AnchorStatus status,AnchorReceipt& out){
		out={req,current.revision?AnchorState::Active:AnchorState::Virgin,status,current,remaining};
		switch(fault){
		case Stale: out=previous; break;
		case Device: out.request.scope.device[0]^=1; break;
		case Key: out.request.scope.key[0]^=1; break;
		case Generation: ++out.request.scope.generation; break;
		case Object: ++out.request.scope.object; break;
		case Purpose: out.request.scope.purpose=AnchorPurpose::Vault; break;
		case Session: out.request.session[0]^=1; break;
		case Op: out.request.operation=AnchorOperation{}; break;
		case Sequence: ++out.request.sequence; break;
		case Before: out.request.before.tag[31]^=1; break;
		case After: out.request.after.tag[31]^=1; break;
		case NoReply: case NoAuth: return false;
		case Missing: out.state=AnchorState::Unknown; break;
		case Jump: out.current=c; break;
		case SameVersion: out.current.tag.back()^=1; break;
		case Revoked: out.state=AnchorState::Revoked; break;
		case Exhausted: out.remaining=0; break;
		case WrongState: out.state=AnchorState::Virgin; break;
		case Increased: ++out.remaining; break;
		case Unknown: out.status=AnchorStatus::Unknown; break;
		default: break;
		}
		previous=out; return true;
	}
	bool read(const AnchorRequest& req,AnchorReceipt& out){
		++reads;
		CHECK(req.operation==AnchorOperation::Read && req.sequence && req.scope==scope && req.session==session);
		return reply(req,AnchorStatus::Read,out);
	}
	template<class Guard> bool replace(const AnchorRequest& req,Guard guard,AnchorReceipt& out){
		++writes;
		CHECK(req.operation==AnchorOperation::Replace && req.sequence && req.scope==scope && req.session==session);
		if(!(current==req.before)){ return reply(req,AnchorStatus::Conflict,out); }
		if(fault==Failed){ return reply(req,AnchorStatus::Failed,out); }
		if(fault!=NoFinalGuard && !guard()){ return reply(req,AnchorStatus::Denied,out); }
		if(fault==GuardTwice){ CHECK(!guard()); }
		if(fault==BeforeCommit){ return false; }
		if(fault!=FakeSuccess){ current=req.after; --remaining; }
		if(fault==AfterCommit){ return false; }
		return reply(req,AnchorStatus::Saved,out);
	}
};
using Anchor=IndependentAnchor<Channel>;

void binding(){
	for(unsigned n=0;n<7;++n){
		Channel ch; auto bad=scope; auto token=session;
		if(n==0){ bad.device={}; }
		if(n==1){ bad.key={}; }
		if(n==2){ bad.generation=0; }
		if(n==3){ bad.object=0; }
		if(n==4){ bad.purpose=AnchorPurpose{}; }
		if(n==5){ token={}; }
		if(n==6){ bad.purpose=static_cast<AnchorPurpose>(255); }
		Anchor anchor(ch,bad,token); OwnerAnchor out=c;
		CHECK(!anchor.load(out) && out==c && !ch.reads);
	}
	for(auto fault:{Channel::Stale,Channel::Device,Channel::Key,Channel::Generation,Channel::Object,Channel::Purpose,
		Channel::Session,Channel::Op,Channel::Sequence,Channel::Before,Channel::After,Channel::Missing,Channel::NoReply,
		Channel::NoAuth,Channel::Revoked,Channel::Exhausted,Channel::WrongState,Channel::Jump,Channel::SameVersion,
		Channel::Increased,Channel::Unknown}){
		Channel ch; ch.current=a; Anchor anchor(ch,scope,session); OwnerAnchor out{};
		CHECK(anchor.load(out) && out==a);
		ch.fault=fault; out=c;
		CHECK(!anchor.load(out) && out==c);
		ch.fault=Channel::None;
		CHECK(!anchor.load(out) && anchor.replace(a,b,allow)==Write::Failed && !ch.writes);
	}
	for(const auto& bad:{record(0,1),record(1,0)}){
		Channel ch; ch.current=bad; Anchor anchor(ch,scope,session); OwnerAnchor out{};
		CHECK(!anchor.load(out));
	}
}

void atomic(){
	Channel ch; Anchor anchor(ch,scope,session); OwnerAnchor out=c;
	CHECK(anchor.replace({},a,allow)==Write::Failed);
	CHECK(anchor.load(out) && out==OwnerAnchor{});
	CHECK(anchor.replace({},a,allow)==Write::Saved && ch.writes==1);
	CHECK(anchor.load(out) && out==a);
	for(const auto& bad:{OwnerAnchor{},a,c,record(2,0),record(2,1)}){
		CHECK(anchor.replace(a,bad,allow)==Write::Failed);
	}
	CHECK(anchor.replace(record(1,2),b,allow)==Write::Conflict && ch.writes==1);
	CHECK(anchor.replace(a,b,[](){return false;})==Write::Denied && ch.writes==1);
	unsigned calls=0;
	CHECK(anchor.replace(a,b,[&](){return ++calls==1;})==Write::Denied && calls==2 && ch.current==a);
	ch.fault=Channel::Failed;
	CHECK(anchor.replace(a,b,allow)==Write::Failed && ch.current==a);
	ch.fault=Channel::None;
	OwnerAnchor proposal=b;
	auto reenter=[&](){
		CHECK(!anchor.load(out) && anchor.replace(a,c,allow)==Write::Failed && anchor.reconcile()==Resolution::Blocked);
		proposal.tag.fill(9); return true;
	};
	CHECK(anchor.replace(a,proposal,reenter)==Write::Saved && ch.current==b);
	// 同じ版の別タグと競合したら自動再試行を許可しない。
	ch.current.tag[31]^=1;
	CHECK(anchor.replace(b,c,allow)==Write::Conflict && !anchor.load(out) && anchor.reconcile()==Resolution::Blocked);
	for(auto r:{1u,UINT32_MAX}){
		Channel end; end.current=record(r,1); if(r==1){ end.remaining=1; }
		Anchor full(end,scope,session);
		CHECK(!full.hasCommitCapacity() && full.load(out) && !full.hasCommitCapacity());
		CHECK(full.replace(out,record(r+1,2),allow)==Write::Failed && !end.writes);
	}
}

void recovery(){
	for(auto fault:{Channel::BeforeCommit,Channel::AfterCommit,Channel::Stale,Channel::After,Channel::NoAuth,
		Channel::FakeSuccess,Channel::NoFinalGuard,Channel::GuardTwice,Channel::Increased,Channel::Unknown}){
		Channel ch; ch.current=a; Anchor anchor(ch,scope,session); OwnerAnchor out=c;
		CHECK(anchor.load(out));
		ch.fault=fault;
		CHECK(anchor.replace(a,b,allow)==Write::Uncertain && !anchor.load(out));
		CHECK(anchor.replace(a,b,allow)==Write::Failed && ch.writes==1);
		ch.fault=Channel::None;
		const auto result=anchor.reconcile();
		if(fault==Channel::NoFinalGuard || fault==Channel::GuardTwice){
			CHECK(result==Resolution::Blocked && !anchor.load(out));
		}else{
			CHECK(result==(ch.current==a?Resolution::Previous:Resolution::Committed));
			CHECK(anchor.load(out) && out==ch.current);
		}
		CHECK(anchor.reconcile()==Resolution::Blocked && ch.writes==1);
	}
	for(auto fault:{Channel::Stale,Channel::NoAuth,Channel::Session,Channel::Device,Channel::Exhausted,
		Channel::SameVersion,Channel::Jump,Channel::Revoked,Channel::Increased}){
		Channel ch; ch.current=a; Anchor anchor(ch,scope,session); OwnerAnchor out{};
		CHECK(anchor.load(out));
		ch.fault=Channel::AfterCommit;
		CHECK(anchor.replace(a,b,allow)==Write::Uncertain);
		ch.fault=fault;
		CHECK(anchor.reconcile()==Resolution::Blocked);
		ch.fault=Channel::None;
		CHECK(!anchor.load(out) && anchor.reconcile()==Resolution::Blocked);
	}
}
}
int main(){
	binding(); atomic(); recovery();
	std::cout<<"Independent anchor binding, CAS and recovery PASS\n";
}
