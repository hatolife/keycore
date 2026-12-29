#include "../keycore/examples/sss44/keyboard.hpp"
#include <cstdlib>
#include <iostream>
#include <set>
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
#include "split_test_wire.hpp"

namespace {
using namespace sss44;
struct Pins {
	bool down[24]{};
	int selected=-1;
	unsigned reads=0;
	void select(unsigned pin){
		CHECK(selected==-1);
		unsigned rows[]={23,22,18,15};
		for(int i=0;i<4;++i){ if(rows[i]==pin){ selected=i; } }
		CHECK(selected>=0);
	}
	void release(unsigned pin){ CHECK(selected>=0 && Rows[selected]==pin); selected=-1; }
	bool low(unsigned pin){
		const unsigned cols[]={24,4,3,2,29,0};
		CHECK(selected>=0);
		for(unsigned i=0;i<6;++i){
			if(cols[i]==pin){ ++reads; CHECK(selected*6+i<22); return down[selected*6+i]; }
		}
		CHECK(false);
		return false;
	}
};
struct Fixture {
	std::uint32_t now=0xffffffc0;
	Pins a,b;
	Scanner local,remote;
	SplitTestWire tx,rx;
	Left<SplitTestWire> left{tx,0xfffffffa};
	Right<SplitTestWire> right{rx};
	Fixture(){ tx.peer=&rx; rx.peer=&tx; left.usb(true,now); }
	void run(unsigned n){
		while(n--){
			a.reads=b.reads=0;
			local.scan(a,now); remote.scan(b,now);
			CHECK(a.reads==22 && b.reads==22 && a.selected==-1 && b.selected==-1);
			left.step(now,local); right.step(now,remote); ++now;
		}
	}
	void expect(keycore::Report expected={}){
		CHECK(left.pending() && *left.pending()==expected);
		left.accepted();
		CHECK(!left.pending());
	}
};
keycore::Report single(std::size_t i){
	keycore::Report r; r.keys[0]=Usages[i]; return r;
}
void keys(){
	Fixture f;
	CHECK(Data==10 && Vbus==25 && Baud==38400);
	f.a.down[22]=f.b.down[23]=true;
	f.run(90); f.expect();
	std::set<unsigned> seen;
	for(unsigned i=0;i<44;++i){
		CHECK(seen.insert(Usages[i]).second && Usages[i]>=4 && Usages[i]<53 && (Usages[i]<40 || Usages[i]>=44));
		bool& down=(i<Count?f.a:f.b).down[i%Count];
		down=true; f.run(4); down=false; f.run(18);
		CHECK(!f.left.pending());
		down=true; f.run(25); f.expect(single(i));
		down=false; f.run(25); f.expect();
	}
	for(int i=0;i<6;++i){ f.a.down[i]=true; }
	f.run(6);
	keycore::Report six{0,{{4,5,6,7,8,9}}};
	f.expect(six);
	f.b.down[0]=true; f.run(26);
	keycore::Report overflow; overflow.keys.fill(1);
	f.expect(overflow);
	f.b.down[0]=false; f.run(26); f.expect(six);
}
void gates(){
	Fixture f;
	f.a.down[1]=f.b.down[2]=true;
	f.run(150); f.expect();
	f.a.down[1]=f.b.down[2]=false;
	f.run(40); CHECK(!f.left.pending());
	f.a.down[0]=true; f.run(10); f.expect(single(0));
	f.b.down[1]=true; f.run(22); CHECK(f.left.pending());
	f.tx.disconnected=f.rx.disconnected=true;
	f.run(65); f.expect(single(0));
	f.tx.disconnected=f.rx.disconnected=false;
	f.run(80); CHECK(!f.left.pending());
	f.b.down[1]=false; f.run(40); f.b.down[1]=true; f.run(25);
	CHECK(f.left.pending());
	f.left.usb(false,f.now); f.run(80);
	CHECK(!f.left.pending() && f.left.current()==keycore::Report{});
	f.left.usb(true,f.now); f.run(110); f.expect();
	f.a.down[0]=f.b.down[1]=false; f.run(50);
	f.b.down[1]=true; f.run(30); f.expect(single(23));
	f.left.retry(); f.expect(single(23));
	// リセット直前の空応答で、リセット後に押したままのキーを通さない。
	f.b.down[1]=false; f.run(40); f.expect();
	f.left.usb(true,f.now); f.b.down[0]=true; f.run(100); f.expect();
	f.b.down[0]=false; f.run(35); f.b.down[0]=true; f.run(25); f.expect(single(22));
	f.rx.fault=true; f.tx.blocked=true; f.run(75); f.expect();
	f.tx.blocked=false; f.run(60); CHECK(!f.left.pending());
}
}
int main(){
	keys(); gates();
	std::cout<<"SSS44 scan, split and HID PASS\n";
}
