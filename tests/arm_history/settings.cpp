#include "../arm_common/report.hpp"
#include "../cmse/exit.hpp"
#include <new>
#define CHECK(x) do { if(!(x)){ report("failed_check",__LINE__); ::finish(1); } }while(false)
#include "../sss44_settings_fixture.hpp"

namespace {
using namespace settings_test;
__attribute__((section(".flash"))) Memory memory;
alignas(Model) Byte workspace[sizeof(Model)];
Model& boot(){ return *new(workspace) Model(memory); }
void exercise(){
	memory.fill(255);
	auto& a=boot();
	a.e.now=0xfffff000;
	a.unlock();
	CHECK(!a.request(change(61))[3]);
	a.reserve(2);
	a.run(200);
	CHECK(a.executions==0);
	a.pair(12,17);
	CHECK(a.executions==1 && !a.hw.steps && !a.board.beginFido());
	a.request(query(2),false);
	a.board.transfer(0x80,true,15); a.board.transfer(0,true,0);
	a.run(25);
	CHECK(!a.hw.steps);
	CHECK(a.finish(2)==State::Saved && a.hw.steps==85 && a.executions==106);
	CHECK(!a.request(change(62))[3]);
	a.reserve(3);
	CHECK(a.board.beginFido() && !a.board.beginFido() && a.board.endFido());
	CHECK(a.status(3)==State::Denied && a.hw.steps==85);
	a.unlock();
	a.reserve(4); a.pair(12,17);
	a.hw.inside=[](){ CHECK(!current->board.execute()); };
	CHECK(a.status(4)==State::Pending);
	a.run(10);
	CHECK(a.status(4)==State::StorageError && a.hw.steps==85);
	a.hw.inside=nullptr;
	a.~Model();
	auto& b=boot();
	b.unlock();
	CHECK(b.read()==61);
	CHECK(!b.request(change(63))[3]);
	b.reserve(1); b.pair(12,17);
	b.hw.cutStep=85; b.hw.cutBytes=4;
	CHECK(b.finish(1)==State::CommitUncertain && b.board.halted());
	b.~Model();
	auto& c=boot();
	c.unlock();
	CHECK(c.read()==63);
	c.reserve(2);
	c.run(30001);
	CHECK(c.status(2)==State::Expired && !c.hw.steps);
	c.~Model();
	report("settings_keyboard",sizeof(a.board));
	report("test_fixture",sizeof(Model));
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
