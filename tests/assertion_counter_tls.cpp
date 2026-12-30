#include "anchor_tls_identity.hpp"
#include "device_fixture.hpp"
#include "../keycore/platform/rp2350/assertion_counter.hpp"

namespace {
using namespace keycore::rp2350;
using Counter=AssertionCounter<Channel>;
using Word=std::uint32_t;
struct Device {
	DeviceKeys keys;
	AnchorScope target{};
	AnchorIdentity identity;
	const std::string path;
	Device(device_fixture::Fixture& f,const std::string& filename):
		target(f.scope()),identity{keys,target},path(filename){
		target.purpose=AnchorPurpose::Assertion; target.object=Counter::Object;
		CHECK(keys.start(device_fixture::boot(target.device),f.enrollment,f.page));
		auto rng=[](Byte* p,std::size_t n){ return n && n<=32 && RAND_bytes(p,static_cast<int>(n))==1; };
		identity.prepare(rng);
		manufacture(path,target);
	}
	template<class Task> void use(Fault fault,Task task){
		connectAnchor(path,fault,target,[&](Channel& ch,Lease& grant,const AnchorId& session){
			Counter counter(keys,ch,target,session);
			task(counter,grant);
		},identity);
	}
};
void exercise(Device& d){
	d.use(Fault::None,[](Counter& c,Lease&){ CHECK(c.enroll(permit)); });
	d.use(Fault::None,[](Counter& c,Lease&){ CHECK(!c.enroll(permit) && c.stopped()); });
	Word next=1;
	for(auto fault:{Fault::Lost,Fault::ChangedReceipt,Fault::Short,Fault::WrongChallenge,Fault::WrongPermit,Fault::ServerRevoked}){
		d.use(fault,[&](Counter& c,Lease&){
			Word n;
			CHECK(c.open() && c.next(n) && n==next);
			CHECK(!c.consume(n,permit) && c.stopped() && !c.confirmed(n));
		});
		if(fault==Fault::Lost || fault==Fault::ChangedReceipt){ ++next; }
		d.use(Fault::None,[&](Counter& c,Lease&){
			Word n;
			CHECK(c.open() && c.next(n) && n==next && c.consume(n,permit) && c.confirmed(n));
			++next;
		});
	}
	d.use(Fault::None,[&](Counter& c,Lease& grant){
		Word n;
		CHECK(c.open() && c.next(n) && n==next && c.consume(n,permit));
		grant.active=false;
		CHECK(!c.confirmed(n) && c.stopped());
		++next;
	});
	// 二つの相互TLS接続で同じ使用前の番号を取得しても、消費できるのは片方だけ。
	d.use(Fault::None,[&](Counter& a,Lease&){
		Word n;
		CHECK(a.open() && a.next(n) && n==next && n==10);
		d.use(Fault::None,[&](Counter& b,Lease&){
			Word m;
			CHECK(b.open() && b.next(m) && m==n && b.consume(m,permit) && b.confirmed(m));
		});
		CHECK(!a.consume(n,permit) && !a.confirmed(n) && a.stopped());
	});
}
}
int main(int argc,char** argv){
	CHECK(argc==2);
	std::signal(SIGPIPE,SIG_IGN);
	device_fixture::Fixture f;
	Device device(f,std::string(argv[1])+"-counter");
	exercise(device);
	std::cout<<"KCSC over mTLS: duplicate enrollment, 6 interrupted commits, reopen, revoked lease and 2 peers PASS\n";
}
