#include <cstdlib>
#include <iostream>
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
#include "boot_medium.hpp"

namespace {
using namespace boot_test;
enum class Transition { Register, Prepare, Select, Confirm, Promote, Reject, Revert };
void arrange(Rig& x,Transition t){
	switch(t){
	case Transition::Register:x.run(); break;
	case Transition::Prepare:x.start(); break;
	case Transition::Select:x.prepare(); break;
	case Transition::Confirm:x.trial(); break;
	case Transition::Promote:x.confirm(); x.monitor.evidence.floor.minimum=25; break;
	case Transition::Reject:x.prepare(); x.next().result=Result::Rejected; break;
	case Transition::Revert:x.trial(); x.booting(); break;
	}
}
bool apply(Rig& x,Transition t){
	switch(t){
	case Transition::Register:return x.act(Check::Commission);
	case Transition::Prepare:return x.act(Check::Prepare);
	case Transition::Confirm:return x.act(Check::Confirm);
	default:return x.select().action!=Action::Stop;
	}
}
void recover(Rig& x,Transition t,unsigned before){
	x.channel.cut=Channel::Cut::None;
	x.booting();
	const auto revision=x.channel.head.revision;
	const bool saved=revision==before+1;
	CHECK(saved || revision==before);
	const auto choice=x.select();
	if(t==Transition::Register && !saved){ CHECK(choice.action==Action::Stop); return; }
	if(t==Transition::Confirm && saved){ CHECK(choice.action==Action::ResolveFloor); return; }
	const bool trial=(t==Transition::Prepare && saved) || (t==Transition::Select && !saved);
	const bool updated=t==Transition::Promote;
	CHECK(choice.action==(trial?Action::TryOnce:Action::Current));
	CHECK(choice.bank==(trial || updated?x.next().rom:x.old().rom));
	if(trial){
		const auto reboot=x.select();
		CHECK(reboot.action==Action::Current && reboot.bank==x.old().rom);
	}
}
void cuts(const TestKey& key){
	using T=Transition;
	unsigned flash=0,io=0,cas=0;
	for(auto t:{T::Register,T::Prepare,T::Select,T::Confirm,T::Promote,T::Reject,T::Revert}){
		Rig base(key);
		arrange(base,t);
		const auto revision=base.channel.head.revision;
		auto count=base;
		CHECK(apply(count,t) && count.channel.head.revision==revision+1);
		for(unsigned op:{1,2}){
			for(unsigned bytes=0;bytes<=256;++bytes){
				auto x=base;
				x.flash.cut=x.flash.operations+op;
				x.flash.partial=bytes;
				CHECK(!apply(x,t) && x.flash.operations==x.flash.cut && x.channel.head.revision==revision);
				recover(x,t,revision); ++flash;
			}
		}
		for(auto failure:{Channel::Cut::Before,Channel::Cut::After,Channel::Cut::Conflict}){
			auto x=base;
			x.channel.cut=failure;
			CHECK(!apply(x,t));
			if(failure==Channel::Cut::Conflict){
				x.booting(); CHECK(x.select().action==Action::Stop);
			}else{
				CHECK(x.channel.head.revision==revision+(failure==Channel::Cut::After));
				recover(x,t,revision);
			}
			++cas;
		}
		for(unsigned what=0;what<4;++what){
			const unsigned n[]={count.flash.reads-base.flash.reads,count.channel.reads-base.channel.reads,
				count.auth.calls-base.auth.calls,count.monitor.checks-base.monitor.checks};
			CHECK(n[what]);
			for(unsigned i=1;i<=n[what];++i){
				auto x=base;
				switch(what){
				case 0:x.flash.failRead=x.flash.reads+i; break;
				case 1:x.channel.failRead=x.channel.reads+i; break;
				case 2:x.auth.fault=x.auth.calls+i; break;
				case 3:x.monitor.deny=x.monitor.checks+i; break;
				}
				CHECK(!apply(x,t));
				recover(x,t,revision); ++io;
			}
		}
	}
	CHECK(flash==3598 && cas==21);
	std::cout<<"Boot transitions: "<<flash<<" partial writes/erasures, "<<cas<<" CAS faults, "<<io<<" I/O and permission faults PASS\n";
}
void tamper(const TestKey& key){
	unsigned changed=0;
	for(auto t:{Transition::Prepare,Transition::Select,Transition::Confirm,Transition::Promote}){
		Rig original(key); arrange(original,t); original.booting();
		const auto active=(original.channel.head.revision-1)%2;
		for(unsigned i=0;i<256;++i){
			auto x=original;
			x.flash.sectors[active][i]^=1;
			CHECK(x.select().action==Action::Stop);
			++changed;
		}
		for(unsigned i=0;i<32;++i){
			auto x=original; x.channel.head.tag[i]^=1;
			CHECK(x.select().action==Action::Stop);
			x=original; x.auth.key[i]^=1;
			CHECK(x.select().action==Action::Stop);
		}
		for(unsigned i=0;i<19;++i){
			auto x=original;
			switch(i){
			case 0:x.channel.remaining=0; break;
			case 1:x.channel.scope.device[0]^=2; break;
			case 2:x.channel.scope.purpose=AnchorPurpose::Element; break;
			case 3:++x.channel.scope.generation; break;
			case 4:x.auth.active=false; break;
			case 5:++x.auth.scope.object; break;
			case 6:x.monitor.granted=false; break;
			case 7:x.monitor.evidence.isolation=Isolation::Result::Boot; break;
			case 8:x.monitor.evidence.floor.minimum=0; break;
			case 9:x.monitor.evidence.floor.bits=48; break;
			case 10:x.monitor.evidence.floor.minimum=72; break;
			case 11:x.policy.role=Pico2Role::Minimal; break;
			case 12:x.policy.layout[0]++; break;
			case 13:x.policy.scope.key[4]++; break;
			case 14:x.old().result=Result::Unavailable; break;
			case 15:x.next().result=Result::Unavailable; break;
			case 16:x.monitor.evidence.launched[0]=1; break;
			case 17:x.monitor.evidence.selfTest=true; break;
			case 18:x.monitor.evidence.running=x.old().rom; break;
			}
			CHECK(x.select().action==Action::Stop && x.flash.operations==original.flash.operations);
		}
	}
	Rig x(key); x.start();
	const auto initial=x.flash;
	CHECK(x.act(Check::Prepare));
	x.flash=initial; x.booting();
	CHECK(x.select().action==Action::Stop);
	CHECK(changed==1024);
	std::cout<<"Boot journal: 1024 frame changes, tag, key, profile, isolation and rollback rejection PASS\n";
}
void evidence(const TestKey& key){
	Rig initial(key); initial.start();
	for(unsigned i=0;i<25;++i){
		auto x=initial;
		auto& n=x.next(); auto& manifest=n.release;
		switch(i){
		case 0:n.result=Result::Rejected; break;
		case 1:++n.board; break;
		case 2:n.role=Pico2Role::Minimal; break;
		case 3:n.layout[0]^=1; break;
		case 4:n.rom.slot=0; break;
		case 5:n.rom.hash[7]++; break;
		case 6:++n.rom.version; break;
		case 7:n.rom.rollback=0; break;
		case 8:manifest.firmware.rollback=0; break;
		case 9:n.romKey=1; break;
		case 10:n.romKey=manifest.firmware.keyMask=3; break;
		case 11:n.romKey=manifest.firmware.keyMask=16; break;
		case 12:n.rom.rollback=manifest.firmware.rollback=23; break;
		case 13:n.rom.rollback=manifest.firmware.rollback=72; break;
		case 14:n.rom.version=manifest.firmware.version=x.old().rom.version; break;
		case 15:n.rom.hash=manifest.firmware.image=x.old().rom.hash; break;
		case 16:manifest.statement=x.old().release.statement; break;
		case 17:manifest.statement={}; break;
		case 18:manifest.generation=x.old().release.generation-1; break;
		case 19:manifest.sequence=x.old().release.sequence; break;
		case 20:manifest.sequence=0; break;
		case 21:x.monitor.evidence.selfTest=false; break;
		case 22:x.monitor.evidence.launched[2]=1; break;
		case 23:x.monitor.evidence.running=n.rom; break;
		case 24:manifest.firmware.rollbackBits=48; break;
		}
		CHECK(!x.act(Check::Prepare) && x.flash.operations==initial.flash.operations);
	}
	Rig trial(key); trial.trial();
	for(unsigned i=0;i<10;++i){
		auto x=trial;
		switch(i){
		case 0:x.monitor.evidence.selfTest=false; break;
		case 1:x.monitor.evidence.launched={}; break;
		case 2:x.monitor.evidence.launched[0]^=1; break;
		case 3:x.monitor.evidence.running=x.old().rom; break;
		case 4:x.next().result=Result::Rejected; break;
		case 5:x.old().result=Result::Rejected; break;
		case 6:x.monitor.evidence.floor.minimum=24; break;
		case 7:++x.next().release.sequence; break;
		case 8:++x.next().release.generation; break;
		case 9:x.next().release.statement[1]^=1; break;
		}
		CHECK(!x.act(Check::Confirm) && !x.act(Check::Authorize) && x.channel.head.revision==3);
	}
	Rig confirmed(key); confirmed.confirm();
	for(unsigned i=0;i<9;++i){
		auto x=confirmed;
		switch(i){
		case 0:x.next().result=Result::Rejected; break;
		case 1:++x.next().release.sequence; break;
		case 2:x.next().romKey=x.next().release.firmware.keyMask=2; break;
		case 3:x.monitor.evidence.floor.minimum=26; break;
		case 4:x.monitor.evidence.floor.minimum=22; break;
		case 5:++x.next().release.generation; break;
		case 6:x.next().release.statement[2]^=1; break;
		case 7:x.next().layout[8]++; break;
		case 8:x.next().rom.hash=x.next().release.firmware.image=x.old().rom.hash; break;
		}
		CHECK(x.select().action==Action::Stop && x.channel.head.revision==4);
	}
	confirmed.old().result=Result::Rejected;
	CHECK(confirmed.select().action==Action::ResolveFloor);
	confirmed.monitor.evidence.floor.minimum=25;
	const auto fresh=confirmed.select();
	CHECK(fresh.action==Action::Current && fresh.bank==confirmed.next().rom);
	Rig cancelled(key); cancelled.prepare();
	++cancelled.next().release.sequence;
	const auto previous=cancelled.select();
	CHECK(previous.action==Action::Current && previous.bank==cancelled.old().rom);
	std::cout<<"Boot evidence: 25 bad proposals, 10 failed confirmations, 9 post-confirmation faults and revocation PASS\n";
}
void boundaries(const TestKey& key){
	for(auto t:{Transition::Register,Transition::Prepare,Transition::Select,Transition::Confirm,
			Transition::Promote,Transition::Reject,Transition::Revert}){
		unsigned minimum=1;
		switch(t){
		case Transition::Prepare:minimum=4; break;
		case Transition::Select:minimum=3; break;
		case Transition::Confirm:minimum=2; break;
		default:break;
		}
		Rig before(key); arrange(before,t);
		for(unsigned remaining=1;remaining<=minimum+1;++remaining){
			auto x=before; x.channel.remaining=remaining;
			CHECK(apply(x,t)==(remaining>minimum));
			CHECK(x.flash.operations==before.flash.operations+(remaining>minimum?2u:0u));
		}
	}
	Rig permitted(key); permitted.start(); permitted.booting();
	permitted.channel.remaining=1;
	CHECK(permitted.select().action==Action::Current && permitted.flash.operations==2);
	Rig invalid(key);
	invalid.monitor.operation=Check::Commission; invalid.run();
	Journal none(invalid.flash,invalid.auth,invalid.channel,invalid.monitor,invalid.policy,{});
	CHECK(!none.commission() && !invalid.flash.operations);
	auto format=profile();
	for(unsigned role=0;role<256;++role){
		format.role=static_cast<Pico2Role>(role);
		format.board=0x50494332;
		CHECK(format.valid()==(role==1 || role==2));
		format.board=0x46473136;
		CHECK(format.valid()==(role==3 || role==4));
	}
}
void transitions(const TestKey& key){
	for(Byte slot:{0,1}){
		Rig ok(key,slot); advance(ok);
		Rig retry(key,slot); fallback(retry);
	}
}
}
int main(){
	TestKey key{};
	CHECK(std::cin.read(reinterpret_cast<char*>(key.data()),key.size()) && std::cin.peek()==EOF);
	transitions(key); cuts(key); tamper(key); evidence(key); boundaries(key);
	std::cout<<"Boot journal: signed evidence model, both banks, trial, floor and fallback PASS\n";
}
