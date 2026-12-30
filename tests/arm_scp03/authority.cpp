#include "secure_environment.hpp"
#include "../element_assertion_cmse.hpp"

namespace {
constexpr Word Header=SealedBytes+Requests::Size+2*24;
const auto* const input=_binary_protected_bin_start;
// 生成用ポリシーで定数の署名要求を使わせない。
ElementHash digest(Byte){ finish(96); }

struct SigningPort;
using FlowType=Authorized<SigningPort>;
struct SigningPort:Port {
	Provision* provision=nullptr;
	FlowType* flow=nullptr;
	void powerDown(){
		Port::powerDown();
		if(pulses!=2){ return; }
		switch(trial()){
		case 3: provision->control.enabled=false; break;
		case 13: flow->sensor.state.now+=15000; break;
		case 14: flow->peer.head.tag[0]^=1; break;
		case 15: provision->remote.current=false; break;
		case 16: flow->service.cancel(); break;
		}
	}
};
struct Signing {
	Provision& state;
	SigningPort& port;
	FlowType& flow;
	unsigned step=0;
	bool done=false;
	void check(Word status){
		const auto n=trial();
		const bool sent=n<=3 || (n>=13 && n<=16);
		CHECK((n==1?status==2:!status) && state.remote.head.revision==3);
		CHECK(port.offset==(sent?SignBytes:0) && port.pulses==(sent?2u:0u) && flow.random.used==sent);
		CHECK(port.halted && !port.poweredUp && state.control.enabled==(n!=3));
		CHECK(flow.peer.head.revision==(sent || n==6?2u:1u) && flow.peer.calls==(sent || n==5 || n==6?2u:1u));
		metrics(port.offset);
		report("counter_revision",flow.peer.head.revision);
		done=true;
	}
};
Signing* active=nullptr;
}
namespace keycore { namespace rp2350 {
Word secureBegin(const AssertionPacket& packet){
	CHECK(active);
	auto& s=*active;
	const auto id=s.flow.service.begin(packet);
	if(!id && !s.done){ s.check(0); }
	return id;
}
Word securePoll(Word id,AssertionReply& reply){
	CHECK(active);
	auto& s=*active;
	if(s.done){ return s.flow.service.poll(id,reply); }
	auto& sensor=s.flow.sensor;
	sensor.tick(++s.step);
	if(trial()==4){
		sensor.state.keys=0;
		if(s.step==samples){ sensor.state.now+=30000; }
	}
	if(trial()==12 && s.step==28){ ++sensor.op.channel; }
	const auto status=s.flow.service.poll(id,reply);
	if(status==1){ CHECK(s.step<samples && !s.flow.random.used && !s.port.pulses && !s.port.offset); }
	else{ s.check(status); }
	return status;
}
} }

alignas(FlowType) static Byte workspace[sizeof(FlowType)];
extern "C" void test(){
	CHECK(trial()>=1 && trial()<=18);
	CHECK(reinterpret_cast<Word>(_binary_protected_bin_end)-reinterpret_cast<Word>(input)==Header+4+2*(GenerateBytes+SignBytes));
	reg(0x50080014)=1;
	installIsolation();
	reg(0xe002ed08)=0x80000000;
	const Requests req{input+SealedBytes};
	auto& p=*new(area) Provision;
	CHECK(p.start(input));
	p.policy.target=req.key();
	const auto* generation=input+Header;
	const auto* assertion=generation+2+2*GenerateBytes;
	CHECK(generation[0]+256u*generation[1]==GenerateBytes && assertion[0]+256u*assertion[1]==SignBytes);
	Port create;
	create.limit=GenerateBytes; create.trace=generation+2;
	CHECK(prepare(p,create,generation-48) && create.halted && !create.poweredUp &&
		create.offset==GenerateBytes && create.pulses==2 && !pool.live);
	Ledger ledger(p,2);
	CHECK(ledger.reg.open());
	SigningPort port;
	port.provision=&p;
	port.limit=SignBytes; port.trace=assertion+2; port.lose=trial()==2;
	auto& flow=*new(workspace) FlowType(p,ledger.reg,port,generation-24,req);
	port.flow=&flow;
	CHECK(flow.prepare(req,trial())==(trial()!=7 && trial()!=8));
	Signing instance{p,port,flow};
	active=&instance;
	enter();
}
