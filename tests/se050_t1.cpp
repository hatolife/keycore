#include "se050_t1_peer.hpp"
namespace {
bool run(Peer& p){
	keycore::Se050T1Probe<Peer> probe(p);
	auto ok=probe.check(version);
	assert(p.halted && p.pulses==1 && p.frames<=3);
	return ok;
}
}

int main(){
	Peer p;
	assert(run(p) && p.frames==3 && p.transactions==12 && p.clocks==77 && p.pending.empty());
	for(unsigned i=1;i<=p.clocks;++i){
		Peer f;
		f.failAt=i;
		assert(!run(f) && f.clocks==i);
	}
	for(unsigned step=0;step<3;++step){
		for(auto fault:{Peer::Crc,Peer::Node,Peer::Sequence,Peer::Length,Peer::Retry,Peer::Wtx,Peer::Chain,
			Peer::Timeout,Peer::Status,Peer::Mismatch,Peer::Tlv}){
			if((!step && (fault==Peer::Status || fault==Peer::Mismatch)) || (step!=2 && fault==Peer::Tlv)){ continue; }
			Peer f;
			f.error=fault; f.target=step;
			assert(!run(f) && f.frames==step+1);
		}
	}
	Peer before,after;
	before.zeros=32; after.zeros=33;
	assert(run(before) && !run(after));
	Peer q;
	keycore::Se050T1Probe<Peer> probe(q);
	auto wrong=version; wrong[0]=7;
	assert(!probe.check(wrong) && !q.pulses);
	Peer nested;
	keycore::Se050T1Probe<Peer> other(nested);
	unsigned callbacks=0;
	q.enter=[&](){ ++callbacks; assert(!other.check(version) && !probe.check(version)); };
	assert(probe.check(version) && !nested.pulses && callbacks==78);
	std::puts("SE050 NXP T=1 resync, SELECT, GetVersion, 77 byte interruptions and response checks PASS");
}
