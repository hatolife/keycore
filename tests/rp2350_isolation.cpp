#include "../keycore/platform/rp2350/isolation.hpp"
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <type_traits>

#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
namespace {
using namespace keycore::rp2350;
using S=Isolation::Snapshot;
using R=Isolation::Result;
using Word=Isolation::Word;

// 判定関数の生成した設定値を正解に使わず、独立のレジスタ値から構成する。
S handoff(){
	S s{};
	s.chip=0x30004927; s.rom=4; s.critical=0x20007; s.debugLock=0x10f;
	s.masked=s.core1Off=s.dmaReset=1;
	s.lock=0xf; s.forceNs=2;
	s.permissions.fill(0x18);
	for(unsigned i:{6u,7u,8u,9u,13u}){ s.permissions[i]=0x1a; }
	s.itns[0]=0x4000; s.aircr=0xfa054008; s.secureVectors=0x10000000;
	s.nsVectors=0x20040000; s.nsStack=0x20080000; s.nsLimit=0x2007e000;
	s.secureStack=s.secureInitial=0x20040000; s.secureLimit=0x2003c000; s.nsInitial=0x20080000;
	s.sau.type=8; s.sau.control=1;
	s.sau.regions[0]={0x20040000,0x2007ffe1};
	s.sau.regions[1]={0x100fffe0,0x100fffe3};
	for(auto* m:{&s.secure,&s.nonsecure}){
		m->type=0x800; m->control=3; m->attributes[0]=0x44;
	}
	s.secure.regions={{
		{4,0x7fe1},{0x10000004,0x100fffe1},{0x20000001,0x2003ffe1},
		{0x20040001,0x2007ffe1},{0x20080001,0x20081fe1},
		{0x40000011,0x5fffffe3},{0xd0000011,0xdfffffe3},{}
	}};
	s.nonsecure.regions={{
		{0x20040004,0x2005ffe1},{0x20060001,0x2007ffe1},
		{0x50100011,0x50100fe3},{0x50110011,0x50113fe3},{},{},{},{}
	}};
	return s;
}
void checks(){
	static_assert(std::is_trivially_copyable<S>::value,"snapshot fields");
	const auto base=handoff();
	CHECK(Isolation::check(base)==R::Match && Isolation::check({})==R::Silicon);
	auto bad=base; bad.rom=3;
	CHECK(Isolation::check(bad)==R::Silicon);
	bad=base; bad.debugLock=0;
	CHECK(Isolation::check(bad)==R::Boot);
	bad=base; bad.permissions[28]=0x1a;
	CHECK(Isolation::check(bad)==R::Access);
	bad=base; bad.sau.regions[7]={0,0x7fe1};
	CHECK(Isolation::check(bad)==R::Attribution);
	bad=base; bad.nonsecure.control=5;
	CHECK(Isolation::check(bad)==R::Memory);
	bad=base; bad.dmaReady=1;
	CHECK(Isolation::check(bad)==R::Processor);
	bad=base; bad.itns[1]=1u<<4;
	CHECK(Isolation::check(bad)==R::Interrupt);
	bad=base; bad.nsStack=0x20082000;
	CHECK(Isolation::check(bad)==R::Entry);
	for(Word control:{1u,2u,4u,8u}){
		bad=base; bad.secureControl=control;
		CHECK(Isolation::check(bad)==R::Processor);
		bad=base; bad.nsControl=control;
		CHECK(Isolation::check(bad)==R::Entry);
	}
	bad=base; bad.secureLimit=0;
	CHECK(Isolation::check(bad)==R::Entry);
	bad=base; bad.nsLimit=0;
	CHECK(Isolation::check(bad)==R::Entry);
	// 署名なしの通常評価版と同じ割当や、引渡しに必要な残量を欠く設定を拒否する。
	bad=base; bad.secureLimit=0x2007e000; bad.secureStack=bad.secureInitial=0x20082000;
	CHECK(Isolation::check(bad)==R::Entry);
	for(Word remaining=0;remaining<=16392;++remaining){
		bad=base; bad.secureStack=0x2003c000+remaining;
		const bool expected=remaining>=14336 && remaining<=16384 && !(remaining&7u);
		CHECK((Isolation::check(bad)==R::Match)==expected);
	}
	bad=base; bad.secureInitial=bad.nsInitial=0;
	CHECK(Isolation::check(bad)==R::Entry);
	unsigned reads=0;
	auto read=[&](Word address){
		CHECK(++reads<=2 && address==(reads==1?0x10000000u:0x20040000u));
		return reads==1?base.secureInitial:base.nsInitial;
	};
	CHECK(Isolation::checkWithVectors(bad,read)==R::Match && reads==2);
	reads=0;
	bad.nsVectors=0x2003ff00;
	CHECK(Isolation::checkWithVectors(bad,read)==R::Entry && !reads);
	bad=base; bad.secure.regions[3].limit=0;
	CHECK(Isolation::checkWithVectors(bad,read)==R::Memory && !reads);
	unsigned refused=0,ignored=0;
	for(std::size_t i=0;i<sizeof(S);i+=sizeof(Word)){
		for(unsigned bit=0;bit<32;++bit){
			auto changed=base;
			auto* bytes=reinterpret_cast<unsigned char*>(&changed)+i;
			Word value;
			std::memcpy(&value,bytes,sizeof value);
			value^=1u<<bit;
			std::memcpy(bytes,&value,sizeof value);
			const bool outside=(i==offsetof(S,chip) && bit==0) || (i==offsetof(S,critical) && bit>=4 && bit<=6) ||
				(i==offsetof(S,aircr) && bit>=16);
			if(outside){ ++ignored; }else{ ++refused; }
			CHECK((Isolation::check(changed)==R::Match)==outside);
		}
	}
	CHECK(ignored==20 && refused==4876);
	std::cout<<"A4 handoff: "<<refused<<" policy bit changes refused, "<<ignored<<" out of scope\n";
}
struct Registers {
	Word type=8,ctrl=1,selected=4;
	unsigned fault=99,writes=0;
	struct Selector {
		Registers& r;
		operator Word() const{ return r.selected; }
		void operator=(Word n){ if(++r.writes!=r.fault){ r.selected=n; } }
	} rnr{*this};
	struct Value {
		Registers& r;
		Word offset;
		operator Word() const{ return 32*r.selected+offset; }
	} rbar{*this,0},rlar{*this,1};
};
void selectors(){
	Registers r;
	Isolation::Map m{};
	CHECK(isolation_detail::readMap(&r,m,8) && r.selected==4 && r.writes==9);
	for(unsigned i=0;i<8;++i){ CHECK(m.regions[i].base==32*i && m.regions[i].limit==32*i+1); }
	CHECK(!isolation_detail::readMap(&r,m,0x800) && r.writes==9);
	for(unsigned i=1;i<=9;++i){
		Registers f; f.fault=i;
		CHECK(!isolation_detail::readMap(&f,m,8));
		if(i<9){ CHECK(f.selected==4); }
	}
}
}
int main(){ checks(); selectors(); }
