#include <cstdlib>
#include <iostream>
#define CHECK(x) do { if(!(x)){ std::cerr<<__FILE__<<":"<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
#include "sss44_history_fixture.hpp"

namespace {
using namespace fg_history;
void basic(){
	Memory data; data.fill(255);
	Rig a(data);
	a.boot(0);
	CHECK(a.store.source()==Source::Empty && a.store.limits().history==3 && a.store.limits().profiles==3);
	a.set(61);
	const auto first=a.image();
	CHECK(a.finish(a.save())==Result::Saved && a.store.revision()==1);
	CHECK(a.device.erases==5 && a.device.programs==80);
	Rig b(data);
	b.boot(1);
	CHECK(b.image()==first && b.finish(b.save())==Result::Unchanged && !b.device.steps);
	b.set(62);
	const auto next=b.image();
	CHECK(b.finish(b.save())==Result::Saved);
	Store::View v;
	CHECK(b.store.list(31,v,b.guard) && v.count==2 && v.revision==2);
	b.edit(Operation::DuplicateProfile,1,'A');
	b.edit(Operation::RestoreHistory,2);
	CHECK(b.image()==first);
	b.edit(Operation::SelectProfile,3);
	CHECK(b.image()==next);
	Rig c(data);
	c.boot(5);
	CHECK(c.image()==next && c.store.list(31,v,c.guard) && v.count==4);
	std::cout<<"SSS44 settings: "<<sizeof(Store)<<" bytes, profiles, history and cold restore PASS\n";
}
void interrupted(bool full){
	Memory base; base.fill(255);
	Rig saved(base);
	saved.boot(0);
	saved.set(61);
	CHECK(saved.finish(saved.save())==Result::Saved);
	saved.set(62);
	CHECK(saved.finish(saved.save())==Result::Saved);
	const auto old=saved.image();
	saved.set(63);
	const auto next=saved.image();
	unsigned count=0;
	for(unsigned step=1;step<=85;++step){
		const unsigned size=step<=5?4096:256;
		for(unsigned n=0;n<=size;++n){
			if(!full && n && n!=1 && n!=3 && n!=4 && n!=size/2 && n!=size-1 && n!=size){ continue; }
			auto copy=base;
			Rig r(copy);
			r.boot(2);
			r.set(63);
			r.device.cutStep=step; r.device.cutBytes=n;
			CHECK(r.finish(r.save())==(step==85?Result::CommitUncertain:Result::StorageError));
			CHECK(r.device.steps==step && r.device.failed);
			if(step==85){ CHECK(!r.store.ready() && !r.save().number); }
			// マーカーは先頭4バイトがCMITで残りは0xff。4バイト揃えば確定側から再開する。
			const bool committed=step==85 && n>=4;
			Rig retry(copy);
			retry.boot(committed?3:2);
			CHECK(retry.image()==(committed?next:old));
			++count;
		}
	}
	std::cout<<"Settings power loss: "<<count<<" partial operations with cold readback PASS\n";
}
void layout(){
	L layout{AuthBoardId,0xef4018,L::Size,0x80000,0x102000,0x3fe000,L::Begin,L::End,L::Size-L::Page,true,true,true,0x500000,0x600000,true};
	FlashLayout old,next;
	CHECK(layout.layouts(old,next));
	const auto geometry=L::geometry();
	const auto sizes=planHistoryMigration(old,next,L::Size,1280,geometry,3,3);
	CHECK(sizes.status==HistoryMigrationStatus::Ready && sizes.simultaneousBytes==49152);
	CHECK(sizes.estimate.payloadBytes==12128 && sizes.estimate.requiredBytes==32768);
	CHECK(estimateHistoryCapacity(geometry,7,3).requiredBytes==2*L::Bank);
	CHECK(estimateHistoryCapacity(geometry,8,3).status==HistoryCapacityStatus::Insufficient);
	Memory empty;
	empty.fill(255);
	Rig d(empty);
	HistoryFlash<Device> port(d.device);
	std::array<Byte,256> bytes{};
	CHECK(!port.capacity() && !port.program(L::Begin,bytes.data(),256));
	CHECK(port.enter()==FlashEnter::Acquired && port.capacity()==L::Size);
	CHECK(!port.erase(L::Begin,L::Sector));
	port.enableStep(true);
	for(std::size_t addr:{std::size_t{0},std::size_t{0x100000},L::Begin-256,L::Begin+1,L::End-8192,
			L::End-256,L::End,L::Size-256,L::Size,SIZE_MAX}){
		CHECK(!port.program(addr,bytes.data(),256) && !port.erase(addr,4096));
	}
	CHECK(!port.erase(L::Begin,256) && !port.program(L::Begin,nullptr,256));
	CHECK(port.erase(L::Begin,4096) && !port.program(L::Begin,bytes.data(),256) && port.leave());
	for(unsigned code=0;code<22;++code){
		Rig r(empty);
		auto& e=r.device.actual;
		switch(code){
		case 0: e.board^=1; break;
		case 1: --e.jedec; break;
		case 2: e.capacity=0x400000; break;
		case 3: e.firmwareEnd=0; break;
		case 4: e.firmwareEnd=0x100001; break;
		case 5: e.authStart-=4096; break;
		case 6: e.authEnd+=4096; break;
		case 7: e.settingsStart=0x3fe000; break;
		case 8: e.settingsEnd=0xffe000; break;
		case 9: e.lastPage=0x3fff00; break;
		case 10: e.secureWrite=false; break;
		case 11: e.nonsecureDenied=false; break;
		case 12: e.bootloaderDenied=false; break;
		case 13: r.device.core=false; break;
		case 14: r.device.failEnter=1; break;
		case 15: r.device.failLeave=1; break;
		case 16: e.stagingStart=L::Begin; e.stagingEnd=L::Begin+0x100000; break;
		case 17: e.stagingStart=L::End-4096; e.stagingEnd=L::End-4096+0x100000; break;
		case 18: e.stagingStart=0xf00000; e.stagingEnd=0x1000000; break;
		case 19: ++e.stagingStart; ++e.stagingEnd; break;
		case 20: --e.stagingEnd; break;
		case 21: e.isolatedStaging=false; break;
		}
		CHECK(!r.store.boot() && !r.store.ready() && !r.device.steps && !r.device.occupied);
	}
	Rig probe(empty);
	probe.boot(0);
	for(unsigned i=1;i<=probe.device.reads;++i){
		Rig r(empty);
		r.device.failRead=i;
		CHECK(!r.store.boot() && !r.store.ready() && !r.device.steps && !r.device.occupied);
	}
	for(unsigned i=1;i<=probe.device.observations;++i){
		Rig r(empty);
		r.device.failEvidence=i;
		CHECK(!r.store.boot() && !r.store.ready() && !r.device.steps && !r.device.occupied);
	}
	std::cout<<"FG16 history: "<<probe.device.observations<<" evidence failures, 22 layout and access failures, "<<probe.device.reads<<" boot read failures PASS\n";
}
void images(){
	Memory media; media.fill(255);
	Rig owner(media);
	owner.boot(0);
	const auto original=owner.image();
	std::array<Action,KeyCount*Layers> actions{};
	DynamicKeymap map(actions.data(),KeyCount,Layers);
	for(unsigned i=0;i<actions.size();++i){ actions[i]=key(4+i%180); }
	std::array<DanceEntry,DanceLimit> entries{};
	for(unsigned i=0;i<DanceLimit;++i){
		auto& d=entries[i];
		d.key=i+1; d.binding.count=3; d.binding.term=185;
		d.binding.taps={key(92),key(93),key(94)}; d.binding.hold=key(97);
		d.binding.multiHoldMask=3; d.binding.multiHolds={key(95),key(96)};
	}
	HistoryMapping::Legacy keys;
	std::array<Byte,16+DanceLimit*DanceRecordSize> dance{};
	CHECK(saveKeymap(map,AuthBoardId,keys.data(),keys.size()));
	CHECK(saveDanceImage(map,AuthBoardId,entries.data(),entries.size(),dance.data(),dance.size()));
	Image complete;
	CHECK(owner.mapping.codec().pack(AuthBoardId,keys,dance.data(),dance.size(),complete));
	for(std::size_t i=0;i<complete.size();++i){
		auto wrong=complete; wrong[i]^=1;
		CHECK(!owner.mapping.stage(wrong) && !owner.mapping.install());
	}
	CHECK(owner.image()==original && owner.mapping.stage(complete) && owner.mapping.install());
	CHECK(owner.image()==complete && owner.ram.danceCount()==32 && owner.finish(owner.save())==Result::Saved);
	Rig reopened(media);
	reopened.boot(1);
	CHECK(reopened.image()==complete && reopened.ram.danceCount()==32);
	// 有効なCRCで機種・内容が不正なものも除外する。
	for(unsigned i=0;i<4;++i){
		auto wrong=complete;
		Byte* p=wrong.data()+16+(i>1?keys.size():0);
		const auto n=i>1?dance.size():keys.size();
		if(i%2==0){ imageWrite32(p+8,0x53533434); }
		else if(i==1){ p[12]=1; }
		else{ p[12+3]=1; }
		imageWrite32(p+n-4,keymapCrc(p,n-4));
		CHECK(!reopened.mapping.stage(wrong) && !reopened.mapping.install() && reopened.image()==complete);
	}
	reopened.ram.event({0,true,42});
	CHECK(!reopened.mapping.stage(original) && !reopened.save().number);
	ConfigPacket request{1,5},reply{};
	imageWrite32(request.data()+4,AuthBoardId); imageWrite32(request.data()+8,keys.size());
	CHECK(owner.ram.exchange(request,reply,1,90,true,true) && !reply[3] && !owner.save().number);
	owner.ram.reset();
	CHECK(owner.mapping.stage(original) && owner.mapping.install() && owner.image()==original);
	CHECK(owner.finish(owner.save())==Result::Saved);
	owner.edit(Operation::RestoreHistory,2);
	CHECK(owner.image()==complete && owner.ram.danceCount()==32);
	std::cout<<"KCHI: 220 actions, 32 dances, 1952 changes, 4 wrong images with valid CRC, key down and active transfer PASS\n";
}
void policy(){
	Memory base; base.fill(255);
	Rig first(base);
	first.boot(0);
	first.set(60);
	const auto original=first.image();
	CHECK(first.finish(first.save())==Result::Saved);
	for(unsigned code=0;code<19;++code){
		auto copy=base;
		Rig r(copy);
		r.boot(1);
		r.set(61);
		const auto next=r.image();
		auto& s=r.store;
		auto& d=r.device;
		CHECK(!s.save(0,1,r.guard).number && !s.save(31,0,r.guard).number);
		auto p=r.save();
		CHECK(p.number && !r.save().number && !d.steps);
		auto wrong=p;
		bool revoked=false;
		switch(code){
		case 0: ++wrong.number; break;
		case 1: ++wrong.context.device; break;
		case 2: ++wrong.context.session; break;
		case 3: ++wrong.context.revision; break;
		case 4: revoked=true; break;
		case 5: d.allowed=false; break;
		case 6: r.set(62); break;
		case 7: s.cancel(); break;
		case 8: d.failEnter=2; break;
		case 9: d.failLeave=2; break;
		case 10: ++d.actual.firmwareEnd; break;
		case 11: d.actual.nonsecureDenied=false; break;
		case 12: d.failRead=d.reads+1; break;
		case 13: d.revokeStep=2; break;
		case 14: d.badStep=7; break;
		case 15: d.badStep=85; break;
		case 16: d.afterCommit=85; break;
		case 17: d.afterCommit=6; break;
		case 18: d.failLeave=2+85+20; break;
		}
		if(code<=7){
			CHECK(s.confirm(wrong,!revoked,r.guard)==(code==7?Result::Conflict:Result::Denied));
		}else{
			auto result=r.finish(p);
			const bool uncertain=code==15 || code==16 || code==18;
			CHECK(result==(uncertain?Result::CommitUncertain:code==17?Result::Aborted:Result::StorageError));
			if(uncertain || (code>=9 && code<=12)){ CHECK(!s.ready()); }
			if(code==8){ CHECK(s.ready()); }
		}
		CHECK(!d.occupied && !s.pending() && s.confirm(p,true,r.guard)==Result::Conflict);
		if(code<=12){ CHECK(!d.steps && copy==base); }
		const bool committed=code==16 || code==18;
		Rig cold(copy);
		cold.boot(committed?2:1);
		CHECK(cold.image()==(committed?next:original));
	}
	for(unsigned code=0;code<6;++code){
		auto copy=base;
		Rig r(copy);
		r.boot(1);
		r.set(61);
		auto& s=r.store;
		auto p=r.save();
		CHECK(s.confirm(p,true,r.guard)==Result::Pending);
		CHECK(s.confirm(p,true,r.guard)==Result::Conflict);
		for(unsigned i=0;i<10;++i){ CHECK(s.advance(p,r.guard)==Result::Pending); }
		CHECK(r.device.steps==10);
		switch(code){
		case 0: p.context.session++; break;
		case 1: r.set(62); break;
		case 2: r.device.allowed=false; break;
		case 3: s.cancel(); break;
		case 4: r.ram.event({0,true,50}); break;
		case 5: break;
		}
		auto guard=[&](){
			if(code==5){
				CHECK(!r.save().number && s.advance(p,r.guard)==Result::Conflict);
				s.cancel();
			}
			return r.guard();
		};
		CHECK(s.advance(p,guard)==(code==3?Result::Conflict:Result::Aborted));
		CHECK(!s.pending() && r.device.steps==10);
		Rig cold(copy);
		cold.boot(1);
		CHECK(cold.image()==original);
	}
	std::cout<<"Settings: 25 approval, storage, cancellation and reentry cases PASS\n";
}
void resize(){
	using Resize=HistorySnapshotResizeStatus;
	Memory data; data.fill(255);
	Rig r(data); r.boot(0);
	auto& s=r.store;
	Store::View v;
	Status status{};
	auto denied=[&](HistoryEditRequest request,Status reason){
		const auto before=data;
		CHECK(!s.edit(31,s.revision(),request,status,r.guard).number);
		CHECK(status==reason && !s.pending() && data==before);
	};
	auto plan=[&](Resize expected,HistoryLimits target,const Word* ids=nullptr,std::size_t n=0){
		const auto before=data;
		auto p=s.resize(31,s.revision(),target,ids,n,v,r.guard);
		CHECK(v.status==expected && s.pending()==(expected==Resize::AwaitingConfirmation));
		CHECK(data==before && (p.number!=0)==s.pending());
		return p;
	};
	for(Byte i=60;i<64;++i){
		r.set(i);
		CHECK(r.finish(r.save())==Result::Saved);
	}
	const auto active=r.image();
	r.set(64);
	const auto trial=r.image();
	const auto full=data;
	CHECK(r.finish(r.save())==Result::Conflict && data==full && s.revision()==4);
	r.edit(Operation::Rename,1,'A');
	r.edit(Operation::SetProtection,2,0,true);
	r.edit(Operation::DuplicateProfile,1,'B');
	r.edit(Operation::DuplicateProfile,2,'C');
	CHECK(r.image()==trial && s.list(31,v,r.guard) && v.count==6 && v.entries[0].name[0]=='A');
	CHECK(v.entries[4].info.id==7 && v.entries[5].info.id==8);
	denied({Operation::DuplicateProfile,1,0,false,1,{{'D'}}},Status::CapacityExceeded);
	denied({Operation::SelectProfile,7},Status::Conflict);
	denied({Operation::RestoreHistory,2},Status::Conflict);
	denied({Operation::Remove,2},Status::Protected);
	plan(Resize::Unchanged,{3,3});
	plan(Resize::CapacityExceeded,{8,3});
	CHECK(v.capacity.fixedLimitExceeded);
	plan(Resize::Protected,{0,3});
	plan(Resize::SelectionRequired,{2,2});
	CHECK(v.capacity.plan.removeHistory==1 && v.capacity.plan.removeProfiles==1);
	const Word protectedIds[]={2,7},wrong[]={3,3},activeId=1;
	plan(Resize::Protected,{2,2},protectedIds,2);
	plan(Resize::Protected,{3,2},&activeId,1);
	plan(Resize::Invalid,{1,3},wrong,2);
	auto expanded=plan(Resize::AwaitingConfirmation,{7,3});
	CHECK(r.finish(expanded)==Result::Saved && s.limits().history==7 && r.image()==trial);
	r.edit(Operation::SetProtection,1,0,true);
	CHECK(r.finish(r.save())==Result::Conflict);
	r.edit(Operation::SetProtection,1);
	CHECK(r.finish(r.save())==Result::Saved && s.list(31,v,r.guard) && v.count==7);
	r.edit(Operation::RestoreHistory,v.entries[6].info.id);
	CHECK(r.image()==active);
	Word removed[]={3,4,7};
	auto shrink=plan(Resize::AwaitingConfirmation,{3,2},removed,3);
	removed[0]=2;
	CHECK(s.confirm(shrink,false,r.guard)==Result::Denied && s.limits().history==7);
	CHECK(s.confirm(shrink,true,r.guard)==Result::Conflict);
	removed[0]=3;
	shrink=plan(Resize::AwaitingConfirmation,{3,2},removed,3);
	removed[0]=2;
	CHECK(r.finish(shrink)==Result::Saved && s.limits().history==3 && s.limits().profiles==2);
	CHECK(s.list(31,v,r.guard) && v.count==5 && v.entries[1].info.id==2 && v.entries[1].info.protectedEntry);
	denied({Operation::RestoreHistory,2},Status::SelectionRequired);
	denied({Operation::RestoreHistory,v.entries[4].info.id,2},Status::Protected);
	r.edit(Operation::RestoreHistory,2,0,false,v.entries[4].info.id);
	const auto restored=r.image();
	CHECK(restored!=active && r.image()[16+12+4*(KeyCount*Layers-1)]==60);
	Rig cold(data);
	cold.boot(s.revision());
	CHECK(cold.image()==restored && cold.store.limits().profiles==2 && cold.store.limits().history==3);
	std::cout<<"Settings: explicit selection, trial preserved, rename, protection, 7+3 capacity and resize PASS\n";
}
struct OldSlots {
	Memory& memory;
	Byte* addr(unsigned slot,std::size_t off,std::size_t len){
		CHECK(slot<2 && off<=4096 && len<=4096-off);
		return memory.data()+memory.size()-8192+4096*slot+off;
	}
	bool erase(unsigned slot){ std::fill_n(addr(slot,0,4096),4096,255); return true; }
	bool read(unsigned slot,std::size_t off,Byte* out,std::size_t n){
		std::copy_n(addr(slot,off,n),n,out); return true;
	}
	bool program(unsigned slot,std::size_t off,const Byte* in,std::size_t n){
		std::copy_n(in,n,addr(slot,off,n)); return true;
	}
};
void migration(){
	Memory data; data.fill(255);
	OldSlots old{data};
	StorageJournal<896,256> legacy;
	Rig source(data);
	source.set(87);
	const auto original=source.image();
	CHECK(legacy.save(old,source.legacy));
	const auto before=data;
	Rig r(data);
	r.boot(1);
	CHECK(r.store.source()==Source::Legacy && r.image()==original && data==before && !r.device.steps);
	r.store.cancel();
	CHECK(r.finish(r.save())==Result::Saved && r.store.source()==Source::Current);
	CHECK(std::equal(data.end()-8192,data.end(),before.end()-8192));
	Rig current(data);
	current.boot(1);
	CHECK(current.store.source()==Source::Current && current.image()==original && !current.device.steps);
	for(unsigned code=0;code<6;++code){
		auto bad=code<3?data:before;
		switch(code){
		case 0: bad[0]^=1; break;
		case 1: bad[L::Bank-1]^=1; break;
		case 2: bad[256]^=1; break;
		case 3: bad[2*L::Bank+1027]^=1; break;
		case 4: bad[2*L::Bank+8]^=1; break;
		case 5: {
			OldSlots wrong{bad};
			auto image=source.legacy;
			imageWrite32(image.data()+8,0x53533434);
			imageWrite32(image.data()+892,keymapCrc(image.data(),892));
			CHECK(legacy.save(wrong,image));
			break;
		}
		}
		Rig cold(bad);
		CHECK(!cold.store.boot() && !cold.store.ready() && !cold.device.steps);
	}
	std::cout<<"Read-only legacy KCKM conversion and 6 malformed records PASS\n";
}
void diagnostic(){
	using Buffer=std::array<Byte,48>;
	Memory setup; setup.fill(255);
	Rig r(setup);
	r.boot(0);
	auto& s=r.store;
	auto& d=r.device;
	auto snapshot=[&](Byte op,Word revision=0,Byte index=0,Byte part=0,Byte expected=0){
		ConfigPacket p{1,op},out{1,op};
		imageWrite32(p.data()+4,revision); p[8]=index; p[9]=part;
		const auto enters=d.enters;
		CHECK(s.diagnostic(p,out)==expected && d.enters==enters);
		return out;
	};
	auto out=snapshot(20);
	CHECK(out[4]==1 && out[5]==3 && out[6]==3 && !out[7] && !out[8] && out[9] && out[10]==10 && out[11]==48);
	CHECK(r.finish(r.save())==Result::Saved);
	const auto enters=d.enters;
	Buffer cmd{};
	imageWrite32(cmd.data(),1);
	cmd[4]=2; cmd[5]=32; cmd[8]=1;
	for(unsigned i=16;i<48;++i){ cmd[i]='A'+i%26; }
	const auto original=cmd;
	auto p=s.queue(31,cmd.data(),cmd.size(),r.guard);
	CHECK(p.number && !s.queue(31,cmd.data(),cmd.size(),r.guard).number && d.enters==enters);
	cmd[8]=42; cmd[16]='!';
	CHECK(s.confirm(p,true,r.guard)==Result::Pending);
	CHECK(snapshot(20)[8]==1);
	snapshot(21,1,1,0,2);
	while(s.pending()){
		const auto result=s.advance(p,r.guard);
		CHECK(result==(s.pending()?Result::Pending:Result::Saved));
	}
	out=snapshot(20);
	CHECK(out[4]==3 && !out[7] && out[8]==2 && imageRead32(out.data()+12)==2);
	out=snapshot(21,2,1);
	CHECK(imageRead32(out.data()+10)==2 && out[14]==1 && out[15]==32);
	for(unsigned i=0;i<4;++i){
		out=snapshot(22,2,1,i);
		CHECK(std::equal(out.begin()+8,out.end(),original.begin()+16+i*8));
	}
	snapshot(20,1,0,0,2);
	snapshot(21,1,0,0,7);
	snapshot(21,2,1,1,2);
	snapshot(22,2,1,4,2);
	snapshot(23,2,0,0,3);
	cmd.fill(0);
	imageWrite32(cmd.data(),2);
	cmd[4]=6; cmd[5]=7; cmd[6]=3;
	const auto reads=d.reads;
	for(unsigned code=0;code<17;++code){
		auto wrong=code<7?original:cmd;
		imageWrite32(wrong.data(),2);
		switch(code){
		case 0: wrong[4]=7; break;
		case 1: wrong[5]=33; break;
		case 2: wrong[6]=1; break;
		case 3: wrong[7]=1; break;
		case 4: wrong[8]=0; break;
		case 5: wrong[12]=3; break;
		case 6: wrong[47]=0xff; break;
		case 7: wrong[7]=11; break;
		case 8: wrong[6]=0; break;
		case 9: wrong[6]=4; break;
		case 10: wrong[7]=1; break;
		case 11: wrong[8]=1; break;
		case 12: wrong[4]=8; break;
		case 13: wrong[0]=1; break;
		case 14: wrong[0]=3; break;
		case 15: case 16: break;
		}
		CHECK(!s.queue(31,code==16?nullptr:wrong.data(),code==15?47:48,r.guard).number && !s.pending() && reads==d.reads);
	}
	CHECK(r.finish(s.queue(31,cmd.data(),48,r.guard))==Result::Saved && snapshot(20)[5]==7);
	imageWrite32(cmd.data(),3);
	CHECK(r.finish(s.queue(31,cmd.data(),48,r.guard))==Result::Unchanged && s.revision()==3);
	cmd[5]=3; cmd[6]=1; cmd[7]=1; cmd[8]=1;
	CHECK(r.finish(s.queue(31,cmd.data(),48,r.guard))==Result::Conflict && s.revision()==3);
	cmd[8]=2;
	CHECK(r.finish(s.queue(31,cmd.data(),48,r.guard))==Result::Saved && snapshot(20)[8]==1);
	Rig again(setup);
	again.boot(4);
	CHECK(again.store.limits().profiles==1);
	std::cout<<"HID: committed metadata, 32-byte name, staged edit and resize, 17 invalid commands PASS\n";
}
}
int main(){
	basic();
	layout();
	images();
	policy();
	resize();
	migration();
	diagnostic();
	interrupted(std::getenv("KEYCORE_HISTORY_SWEEP")!=nullptr);
}
