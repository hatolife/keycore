#include "device_fixture.hpp"
#include "../keycore/platform/rp2350/assertion_counter.hpp"
#define CHECK(v) do { if(!(v)){ std::cerr<<__LINE__<<": "<<#v<<'\n'; std::exit(1); } }while(false)

namespace {
using namespace device_fixture;
using Word=std::uint32_t;
using Hash=std::array<Byte,32>;
using Heads=std::array<Hash,5>;
bool allow(){ return true; }
bool deny(){ return false; }

enum class Fault { None, LostBefore, LostAfter, LostRead, Replay, Forged, Skipped, Double };
struct Endpoint {
	OwnerAnchor head{};
	Word remaining=1000000,reads=0,replaces=0,commits=0;
	Fault fault=Fault::None;
	bool offline=false;
	std::function<void()> during;
	bool read(const AnchorRequest& req,AnchorReceipt& receipt){
		++reads;
		if(offline){ return false; }
		receipt={req,head.revision?AnchorState::Active:AnchorState::Virgin,AnchorStatus::Read,head,remaining};
		return true;
	}
	template<class Guard> bool replace(const AnchorRequest& req,Guard guard,AnchorReceipt& reply){
		CHECK(req.scope.purpose==AnchorPurpose::Assertion && req.scope.object==0x4b435343 && req.session!=AnchorId{});
		++replaces;
		if(during){ during(); }
		if(offline || fault==Fault::LostBefore || !remaining || !(head==req.before) ||
			(fault!=Fault::Skipped && !guard())){ return false; }
		if(fault==Fault::Double){ CHECK(!guard()); return false; }
		head=req.after; ++commits; --remaining;
		reply={req,AnchorState::Active,AnchorStatus::Saved,head,remaining};
		if(fault==Fault::Replay){ --reply.request.sequence; }
		if(fault==Fault::Forged){ reply.current.tag[2]^=1; }
		if(fault==Fault::LostRead){ offline=true; }
		return fault!=Fault::LostAfter;
	}
};
using Counter=AssertionCounter<Endpoint>;
struct Environment {
	Heads tags{};
	DeviceKeys keys;
	AnchorScope scope{};
	Endpoint enrolled;
	Word sessions=0;
	AnchorId session(){
		AnchorId id{};
		vault_data_detail::put32(id.data(),++sessions);
		return id;
	}
	Environment(){
		for(auto& h:tags){ CHECK(std::cin.read(reinterpret_cast<char*>(h.data()),h.size())); }
		Fixture f;
		scope=f.scope(); scope.purpose=AnchorPurpose::Assertion; scope.object=Counter::Object;
		CHECK(keys.start(boot(scope.device),f.enrollment,f.page));
		Counter setup(keys,enrolled,scope,session());
		CHECK(setup.enroll(allow) && enrolled.commits==1 && enrolled.head.revision==1 && enrolled.head.tag==tags[0]);
	}
};
void issuance(Environment& e){
	auto remote=e.enrolled;
	Word n=0;
	Counter a(e.keys,remote,e.scope,e.session());
	CHECK(a.open() && a.next(n) && n==1);
	a.cancel();
	CHECK(a.next(n) && n==1 && a.consume(n,allow) && remote.head.tag==e.tags[1]);
	CHECK(a.confirmed(n) && !a.confirmed(n) && a.stopped());
	Counter b(e.keys,remote,e.scope,e.session());
	CHECK(b.open() && b.next(n) && n==2 && b.consume(n,allow) && remote.head.tag==e.tags[2]);
	b.cancel();
	CHECK(b.next(n) && n==3 && !b.consume(n-1,allow) && b.stopped() && remote.head.revision==3);
	Counter c(e.keys,remote,e.scope,e.session());
	CHECK(c.open() && !c.confirmed(2));
	Counter d(e.keys,remote,e.scope,e.session());
	CHECK(d.open() && !d.consume(3,allow));
	CHECK(remote.commits==3);
	std::cout<<"KCSC: registration, 2 commits, unused, consumed and cancelled counts PASS\n";
}
void snapshots(Environment& e){
	for(unsigned i=0;i<7;++i){
		auto remote=e.enrolled;
		Counter counter(e.keys,remote,e.scope,e.session());
		Word n=1;
		if(i){
			CHECK(counter.open() && counter.snapshot(n) && !n && counter.snapshot(n) && !n && remote.commits==1);
		}
		switch(i){
		case 0: break;
		case 1: remote.head.tag[3]^=1; break;
		case 2: remote.offline=true; break;
		case 3: remote.remaining=1; break;
		case 4: CHECK(counter.next(n)); break;
		case 5: CHECK(counter.next(n) && counter.consume(n,allow)); break;
		case 6:
			CHECK(counter.next(n) && counter.consume(n,allow) && counter.confirmed(n));
			CHECK(counter.snapshot(n) && n==1 && remote.commits==2);
			remote.head=e.enrolled.head; break;
		}
		n=9;
		CHECK(!counter.snapshot(n) && !n && counter.stopped() && !counter.next(n));
	}
	std::cout<<"KCSC: read-only creation count, 7 snapshot faults PASS\n";
}
void failures(Environment& e){
	for(unsigned i=0;i<44;++i){
		auto remote=e.enrolled;
		auto scope=e.scope;
		auto session=e.session();
		switch(i){
		case 0: remote.head={}; break;
		case 1: ++remote.head.revision; break;
		case 2: remote.offline=true; break;
		case 3: remote.remaining=1; break;
		case 4: ++scope.key[0]; break;
		case 5: ++scope.device[0]; break;
		case 6: ++scope.generation; break;
		case 7: ++scope.object; break;
		case 8: scope.purpose=AnchorPurpose::Element; break;
		case 9: session={}; break;
		case 10: remote.remaining=0; break;
		case 11: scope.purpose=AnchorPurpose::Firmware; break;
		default: remote.head.tag[i-12]^=1; break;
		}
		Counter c(e.keys,remote,scope,session);
		Word n=4;
		CHECK(!c.open() && c.stopped() && !c.next(n) && !n && !c.enroll(allow) && remote.commits==1);
	}
	for(unsigned i=0;i<4;++i){
		Endpoint remote;
		if(i==0){ remote=e.enrolled; }
		if(i==1){ remote.remaining=2; }
		if(i==2){ remote.fault=Fault::LostBefore; }
		const auto before=remote.head;
		Counter c(e.keys,remote,e.scope,e.session());
		CHECK(!c.enroll(i==3?deny:allow) && c.stopped() && remote.head==before);
	}
	auto remote=e.enrolled;
	remote.head={UINT32_MAX-1,e.tags[3]};
	Counter c(e.keys,remote,e.scope,e.session());
	Word n;
	CHECK(c.open() && c.next(n) && n==UINT32_MAX-1 && c.consume(n,allow) && c.confirmed(n));
	CHECK(remote.head.revision==UINT32_MAX && remote.head.tag==e.tags[4] && !c.next(n));
	Counter exhausted(e.keys,remote,e.scope,e.session());
	CHECK(!exhausted.open() && remote.commits==2);
	std::cout<<"KCSC: 44 wrong records or identities, 4 enrollment failures and revision exhaustion PASS\n";
}
void interrupted(Environment& e){
	for(auto fault:{Fault::LostBefore,Fault::LostAfter,Fault::LostRead,Fault::Replay,Fault::Forged,Fault::Skipped,Fault::Double}){
		auto remote=e.enrolled;
		Counter c(e.keys,remote,e.scope,e.session());
		Word n;
		CHECK(c.open() && c.next(n) && n==1);
		remote.fault=fault;
		CHECK(!c.consume(n,allow) && c.stopped() && !c.confirmed(n) && !c.consume(n,allow));
		const bool committed=fault!=Fault::LostBefore && fault!=Fault::Double;
		CHECK(remote.commits==(committed?2u:1u) && remote.replaces==2);
		remote.offline=false; remote.fault=Fault::None;
		Counter after(e.keys,remote,e.scope,e.session());
		CHECK(after.open() && after.next(n) && n==remote.commits);
		CHECK(after.consume(n,allow) && after.confirmed(n) && remote.head.tag==e.tags[n]);
	}
	for(unsigned fail=1;fail<=6;++fail){
		auto remote=e.enrolled;
		Counter c(e.keys,remote,e.scope,e.session());
		Word n=0,count=0;
		CHECK(c.open() && c.next(n));
		CHECK(!c.consume(n,[&](){ return ++count!=fail; }) && count==fail && !c.confirmed(n));
		CHECK(remote.head.revision==(fail>=5?2u:1u));
	}
	auto remote=e.enrolled;
	Counter c(e.keys,remote,e.scope,e.session());
	Word n;
	CHECK(c.open() && c.next(n));
	remote.during=[&](){ c.cancel(); };
	CHECK(!c.consume(n,allow) && c.stopped() && remote.commits==1);
	remote.during={};
	Counter a(e.keys,remote,e.scope,e.session()),b(e.keys,remote,e.scope,e.session());
	Word m;
	CHECK(a.open() && b.open() && a.next(n) && b.next(m) && m==n);
	// 直前の読取りとCASの間で別のセッションが先に確定する。
	bool inside=false;
	remote.during=[&](){
		if(inside){ return; }
		inside=true; CHECK(b.consume(m,allow)); inside=false;
	};
	CHECK(!a.consume(n,allow) && a.stopped() && b.confirmed(m) && remote.commits==2);
	remote.during={};
	CHECK(b.next(n) && b.consume(n,allow));
	remote.head=e.enrolled.head;
	CHECK(!b.confirmed(n) && b.stopped());
	std::cout<<"KCSC: 7 response/commit faults, 6 revoked guards, reentry, race and late rollback PASS\n";
}
void load(Environment& e){
	const Word count=std::getenv("KEYCORE_ASSERTION_LOAD")?365300:100;
	auto remote=e.enrolled;
	const auto reads=remote.reads;
	remote.remaining=count+1;
	Counter c(e.keys,remote,e.scope,e.session());
	CHECK(c.open());
	Word value;
	for(Word i=1;i<=count;++i){
		CHECK(c.next(value) && i==value && c.consume(value,allow) && c.confirmed(value));
	}
	CHECK(!c.next(value) && !value && c.stopped() && remote.commits==count+1 && remote.remaining==1);
	CHECK(remote.reads-reads==4*count+2);
	std::cout<<"KCSC: "<<count<<" simulated assertions, "<<remote.reads-reads<<" reads, 1 write left PASS\n";
}
}
int main(){
	Environment e;
	issuance(e); snapshots(e); failures(e); interrupted(e); load(e);
}
