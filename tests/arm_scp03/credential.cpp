#ifdef KEYCORE_CMSE_SERVICES
#include "../arm_services/credential.hpp"
#else
#include "secure_environment.hpp"
#endif
#include "../element_credential_cmse.hpp"
#include "../../keycore/platform/rp2350/cmse_credential.h"

namespace {
constexpr Word Pair=GenerateBytes+SignBytes, Total=Pair+SignBytes;
constexpr Word Header=SealedBytes+2*Message::Size+CreationRandom::Size;
const auto* const input=_binary_protected_bin_start;
ElementHash digest(Byte){ finish(96); }

struct CreationPort;
using FlowType=RegistrationFlow<CreationPort>;
struct CreationPort:Port {
	Provision* provision=nullptr;
	FlowType* flow=nullptr;
	void powerDown(){
		Port::powerDown();
		if(pulses==2 && trial()==14){ provision->control.enabled=false; }
		if(pulses==4){
			switch(trial()){
			case 16: flow->peer.head.tag[0]^=1; break;
			case 17: provision->remote.current=false; break;
			case 18: flow->sensor.state.now+=15000; break;
			case 19: flow->make.cancel(); break;
			}
		}
	}
};
struct Creation {
	Provision& state;
	CreationPort& port;
	FlowType& flow;
	unsigned step=0;
	bool created=false,started=false,done=false;
	void check(Word status){
		const auto n=trial();
		const bool signedData=n==1 || n==26;
		const bool consumed=signedData || n==25;
		CHECK(!done && (n==1?status==2:!status));
		CHECK(flow.peer.head.revision==(consumed?2u:1u) && flow.peer.calls==(consumed?2u:1u));
		CHECK(port.halted && !port.poweredUp && port.offset<=Total);
		CHECK(state.remote.head.revision==(n==11 || n==13?2u:(n==12 || (n>=14 && n<=19) || created)?3u:1u));
		if(signedData){ CHECK(port.offset==Total && port.pulses==6 && flow.random.used==116); }
		else if(created || (n>=15 && n<=19)){
			CHECK(port.offset==Pair && port.pulses==4 && flow.random.used==92);
		}else if(n>=11 && n<=14){
			CHECK((n==11?(port.offset && port.offset<GenerateBytes):port.offset==GenerateBytes) &&
				port.pulses==2 && flow.random.used==68);
		}else{ CHECK(!port.offset && !port.pulses && !flow.random.used); }
		metrics(port.offset);
		report("counter_revision",flow.peer.head.revision);
		report("ledger_revision",state.remote.head.revision);
		done=true;
	}
};
Creation* active=nullptr;
}
namespace keycore { namespace rp2350 {
Word secureCredentialPoll(Word ticket,CredentialReply& reply){
	CHECK(active);
	auto& s=*active;
	if(s.done || s.created){ return s.flow.make.poll(ticket,reply); }
	auto& sensor=s.flow.sensor;
	sensor.tick(++s.step);
	if(trial()==6){
		sensor.state.keys=0;
		if(s.step==samples){ sensor.state.now+=30000; }
	}
	if(s.step==28){
		if(trial()==7){ ++sensor.op.channel; }
		if(trial()==8){ sensor.state.settings=true; }
		if(trial()==9){ s.flow.make.cancel(); }
	}
	const Word status=s.flow.make.poll(ticket,reply);
	if(status==1){ CHECK(s.step<samples && empty(reply) && !s.flow.random.used && !s.port.pulses && !s.port.offset); }
	else if(status==2){
		CHECK((trial()==1 || trial()>=23) && s.step==samples && reply.size>300 && !reply.bytes[0]);
		CHECK(s.port.offset==Pair && s.port.pulses==4 && s.flow.random.used==92 && s.state.remote.head.revision==3);
		CHECK(s.flow.peer.head.revision==1 && s.flow.peer.calls==1);
		s.created=true; s.step=0;
	}else{ CHECK(empty(reply)); s.check(status); }
	return status;
}
Word secureBegin(const AssertionPacket& packet){
	CHECK(active);
	auto& s=*active;
	if(s.done || !s.created || s.started){ return 0; }
	s.started=true;
	// 試験器が先に用意した次の認証要求をここで保護側だけに受け付ける。
	AssertionPacket expected{};
	CHECK(s.flow.authorize({input+SealedBytes+Message::Size},expected));
	const auto id=s.flow.get.begin(packet);
	if(!id){ s.check(0); }
	return id;
}
Word securePoll(Word id,AssertionReply& reply){
	CHECK(active);
	auto& s=*active;
	if(s.done || !s.started){ return 0; }
	s.flow.sensor.tick(++s.step);
	const Word status=s.flow.get.poll(id,reply);
	if(status==1){ CHECK(s.step<samples && s.flow.random.used==92 && s.port.offset==Pair); }
	else{ s.check(status); }
	return status;
}
}}

alignas(FlowType) static Byte workspace[sizeof(FlowType)];
static void exercise(Provision& p){
	const auto n=trial();
	CHECK(n>=1 && n<=26 && reinterpret_cast<Word>(_binary_protected_bin_end)-reinterpret_cast<Word>(input)==Header+2*Total);
	CHECK(p.start(input));
	Ledger ledger(p,1);
	CHECK(ledger.reg.enroll(p.control.registration,[&](const auto& r){ return p.control.current(r); }));
	CreationPort port;
	port.provision=&p;
	port.limit=n==13?GenerateBytes:n==15?Pair:Total;
	port.lose=n==13 || n==15 || n==26;
	port.trace=input+Header;
	const Message command{input+SealedBytes};
	auto& flow=*new(workspace) FlowType(p,ledger.reg,port,port.trace-CreationRandom::Size,command);
	port.flow=&flow;
	const auto ticket=flow.begin(command,n);
	CHECK(ticket==(n>=2 && n<=5?0u:1u));
	if(n==10){ flow.random.fail=true; }
	if(n==11 || n==12){ p.remote.after=n==11?2:3; }
	if(n==21){ p.remote.remaining=2; }
	if(n==22){ flow.peer.head.tag[2]^=1; }
	if(n==25){ flow.peer.lost=true; }
	Creation instance{p,port,flow};
	active=&instance;
	CHECK(!keycore_credential_poll(1,0x80020100,418) && !instance.step);
	enter();
	CHECK(instance.done);
	active=nullptr;
	flow.~FlowType();
	mbedtls_platform_zeroize(workspace,sizeof workspace);
}
#ifdef KEYCORE_CMSE_SERVICES
extern "C" void run_fido(Word selected){
	CHECK(!scenario && !active);
	scenario=selected;
#else
extern "C" void test(){
#endif
	auto& p=*new(area) Provision;
	exercise(p);
	p.keys.stop();
	p.~Provision();
	mbedtls_platform_zeroize(area,sizeof area);
}
