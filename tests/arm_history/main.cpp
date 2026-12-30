#include "../arm_common/report.hpp"
#include "../cmse/exit.hpp"
#include <new>
#define CHECK(x) do { if(!(x)){ report("failed_check",__LINE__); ::finish(1); } }while(false)
#include "../sss44_history_fixture.hpp"

namespace {
using namespace fg_history;
__attribute__((section(".flash"))) Memory memory;
alignas(Rig) Byte workspace[sizeof(Rig)];
Rig& setup(Word revision){
	auto* r=new(workspace) Rig(memory);
	r->boot(revision);
	return *r;
}
void exercise(){
	memory.fill(255);
	Rig& a=setup(0);
	a.set(61);
	CHECK(a.finish(a.save())==Result::Saved);
	CHECK(a.device.steps==85 && a.device.programs==80 && a.device.erases==5);
	CHECK(a.finish(a.save())==Result::Unchanged && a.device.steps==85);
	a.~Rig();
	Rig& b=setup(1);
	b.set(62);
	CHECK(b.finish(b.save())==Result::Saved);
	b.edit(Operation::DuplicateProfile,1,'A');
	b.edit(Operation::RestoreHistory,2);
	b.edit(Operation::SelectProfile,3);
	b.edit(Operation::SetProtection,2,0,true);
	Store::View view;
	CHECK(b.store.list(31,view,b.guard) && view.count==4 && view.revision==6);
	b.device.cutStep=b.device.steps+85;
	b.device.cutBytes=3;
	b.set(63);
	CHECK(b.finish(b.save())==Result::CommitUncertain && !b.store.ready());
	b.~Rig();
	Rig& c=setup(6);
	CHECK(c.image()[16+12+4*(KeyCount*Layers-1)]==62);
	c.set(63);
	CHECK(c.finish(c.save())==Result::Saved);
	c.~Rig();
	Rig& d=setup(7);
	CHECK(d.image()[16+12+4*(KeyCount*Layers-1)]==63);
	auto p=d.store.resize(31,7,{7,3},nullptr,0,view,d.guard);
	CHECK(view.status==HistorySnapshotResizeStatus::AwaitingConfirmation && !d.device.steps);
	CHECK(d.finish(p)==Result::Saved && d.store.limits().history==7);
	d.set(64);
	p=d.save();
	CHECK(d.store.confirm(p,true,d.guard)==Result::Pending);
	CHECK(d.store.advance(p,d.guard)==Result::Pending);
	auto cancel=[&](){ d.store.cancel(); return true; };
	CHECK(d.store.advance(p,cancel)==Result::Aborted && d.device.steps==86);
	p=d.save();
	++p.context.session;
	CHECK(d.store.confirm(p,true,d.guard)==Result::Denied && d.device.steps==86);
	d.~Rig();
	Rig& e=setup(8);
	CHECK(e.image()[16+12+4*(KeyCount*Layers-1)]==63 && e.store.limits().history==7);
	e.set(65);
	e.device.actual.bootloaderDenied=false;
	CHECK(e.finish(e.save())==Result::StorageError && !e.store.ready() && !e.device.steps);
	e.~Rig();
	Rig& f=setup(8);
	Byte command[48]={8,0,0,0,0,1,0,0,1};
	command[16]='Z';
	const auto before=f.device.reads;
	p=f.store.queue(31,command,sizeof(command),f.guard);
	CHECK(p.number && before==f.device.reads);
	command[16]='X';
	CHECK(f.finish(p)==Result::Saved);
	ConfigPacket request{1,22,0,0,9},reply{};
	CHECK(!f.store.diagnostic(request,reply) && reply[8]=='Z');
	f.~Rig();
	report("history_store",sizeof(Store));
	report("ram_mapping",sizeof(RamMapping));
	report("settings_image",sizeof(Image));
	report("test_fixture",sizeof(Rig));
}
}
extern "C" volatile Word stack_bottom[4096];
extern "C" void test(){
	exercise();
	Word n=0;
	while(n<4096 && stack_bottom[n]==0xaabbccdd){ ++n; }
	report("stack_written",(4096-n)*4);
	CHECK(n>=256 && n<4096);
	finish(0);
}
