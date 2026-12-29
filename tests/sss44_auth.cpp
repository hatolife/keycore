#include "../keycore/examples/sss44/auth_keyboard.hpp"
#include <cstdlib>
#include <iostream>
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
#include "split_test_wire.hpp"

namespace {
using namespace sss44;
bool mounted=true,suspended=false;
std::uint32_t generation=1;
struct Pins {
	Keys down{};
	unsigned row=4;
	void select(unsigned pin){
		CHECK(row==4);
		for(unsigned i=0;i<4;++i){ if(Rows[i]==pin){ row=i; } }
		CHECK(row<4);
	}
	void release(unsigned pin){ CHECK(row<4 && Rows[row]==pin); row=4; }
	bool low(unsigned pin){
		for(unsigned i=0;i<6;++i){
			if(Cols[i]==pin){ CHECK(row*6+i<Count); return down[row*6+i]; }
		}
		CHECK(false); return false;
	}
};
struct Fixture;
Fixture* current=nullptr;
keycore::PresenceInput read();
struct Fixture {
	std::uint32_t now=0xffffff80u;
	Pins a,b;
	Scanner remote;
	SplitTestWire tx,rx;
	AuthKeyboard<SplitTestWire> left{tx,0xfffffffc};
	Right<SplitTestWire> right{rx};
	int result=0;
	Fixture(){
		tx.peer=&rx; rx.peer=&tx; current=this; mounted=true; suspended=false; generation=1;
		CHECK(left.configure(read));
	}
	~Fixture(){ keycore_presence_end(); current=nullptr; }
	bool online() const{ return mounted && !suspended; }
	void run(unsigned n,bool suppress=false){
		while(n--){
			++now;
			left.step(a,now,online(),generation); remote.scan(b,now); right.step(now,remote);
			if(keycore::presenceActive() && !result && !(now%2)){ result=keycore_presence_poll(true,now); }
			if(const auto* report=left.pending()){
				if(suppress){ for(auto k:report->keys){ CHECK(k!=47); } }
				left.accepted();
			}
		}
	}
	void start(unsigned timeout=30000){
		result=0;
		CHECK(keycore_presence_begin(now,timeout));
		CHECK(!keycore_presence_begin(now,timeout));
		CHECK(!left.configure(read));
	}
	void finish(int code){ keycore_presence_end_at(code,now); CHECK(keycore_presence_poll(false,now)==2); }
	bool pressed(std::uint8_t k) const{
		for(auto u:left.current().keys){ if(k==u){ return true; } }
		return false;
	}
	keycore::ConfigPacket request(keycore::ConfigPacket req){
		keycore::ConfigPacket out{};
		left.set(req.data(),req.size(),online(),generation);
		CHECK(left.get(out.data(),out.size(),online(),generation)==16);
		CHECK(!left.get(out.data(),out.size(),online(),generation));
		return out;
	}
};
keycore::PresenceInput read(){
	return current->left.input(current->now,current->online(),generation);
}
void approval(){
	Fixture f;
	CHECK(!keycore_presence_begin(f.now,30000));
	f.a.down[18]=true; f.run(90);
	CHECK(!keycore_presence_begin(f.now,30000));
	f.a.down[18]=false; f.run(12);
	f.start(); f.run(25,true);
	CHECK(keycore::presenceGestureArmed());
	// 右の同位置、USBからのBOOTSEL相当値、別の左キーは承認に使わない。
	f.b.down[18]=true; f.a.down[0]=true; f.run(1100,true);
	CHECK(f.pressed(9) && f.pressed(48) && !f.result && !keycore::presenceGestureComplete());
	f.a.down[18]=true; f.run(1010,true);
	CHECK(!f.result && !keycore::presenceGestureComplete());
	f.run(20,true); CHECK(keycore::presenceGestureComplete() && !f.result);
	f.a.down[18]=false; f.run(18,true); CHECK(!f.result);
	f.run(8,true); CHECK(f.result==1 && f.pressed(9) && f.pressed(48));
	CHECK(keycore_presence_poll(false,f.now)==2);
	f.finish(0);
	CHECK(keycore::presenceNotice(f.now)==keycore::PresenceEvent::Accepted);
	f.a.down[18]=true; f.run(6); CHECK(f.pressed(47));
	f.start(); f.run(1200,true);
	CHECK(!f.result && !keycore::presenceGestureArmed());
	f.a.down[18]=false; f.run(25,true); CHECK(!f.result && keycore::presenceGestureArmed());
	f.a.down[18]=true; f.run(700,true);
	f.a.down[18]=false; f.run(4,true);
	f.a.down[18]=true; f.run(1100,true);
	f.a.down[18]=false; f.run(25,true); CHECK(!f.result);
	f.finish(2);
}
void interruption(){
	for(unsigned delay:{1u,4u,5u,6u,25u,1025u}){
		Fixture f;
		f.run(90); f.start(); f.run(25,true);
		f.a.down[18]=true; f.run(delay,true); f.finish(2);
		f.run(40,true); CHECK(!f.pressed(47));
		f.a.down[18]=false; f.run(12,true);
		f.a.down[18]=true; f.run(6); CHECK(f.pressed(47));
		f.a.down[18]=false; f.run(6); CHECK(!f.pressed(47));
	}
	for(unsigned reason=0;reason<6;++reason){
		Fixture f;
		f.run(90); f.start(reason==0?1100:30000); f.run(25,true);
		f.a.down[18]=true; f.run(1030,true); CHECK(keycore::presenceGestureComplete());
		if(reason==0){ f.run(48,true); }
		if(reason==1){ ++generation; }
		if(reason==2){ suspended=true; }
		if(reason==3){ mounted=false; }
		if(reason==4){ f.now+=101; }
		if(reason==5){ f.now+=6; f.result=keycore_presence_poll(false,f.now); }
		f.run(4,true); CHECK(f.result==2); f.finish(reason==0?1:2);
		mounted=true; suspended=false; ++generation; f.run(100,true);
		CHECK(!f.pressed(47) && !keycore_presence_begin(f.now,30000));
		f.a.down[18]=false; f.run(30,true); f.start(); f.run(30,true);
		CHECK(!f.result); f.finish(2);
	}
}
void mapping(){
	Fixture f; f.run(90); f.start(); f.run(25,true);
	auto info=f.request({1,1});
	CHECK(info[3]==0 && info[4]==44 && info[6]==1 && info[8]==0 && info[9]==0);
	auto id=f.request({1,4});
	CHECK(id[3]==0 && id[8]==0x36 && id[9]==0x31 && id[10]==0x47 && id[11]==0x46);
	for(std::uint8_t i=0;i<44;++i){
		CHECK(f.request({1,3,0,0,i,0,0,0,8})[3]==4);
		auto action=f.request({1,2,0,0,i}); CHECK(action[3]==0 && action[8]==Usages[i]);
	}
	CHECK(f.request({1,2,0,0,44})[3]==2 && f.request({1,5})[3]==3);
	keycore::ConfigPacket req{1,1};
	f.left.set(req.data(),16,true,generation);
	++generation;
	CHECK(!f.left.get(req.data(),16,true,generation));
	f.run(5); CHECK(f.result==2); f.finish(2);
	f.left.set(req.data(),16,true,generation);
	f.left.set(nullptr,0,true,generation);
	CHECK(!f.left.get(req.data(),16,true,generation));
	// 全解放後でも古いセッションや古い走査を承認の根拠にしない。
	f.now+=6; CHECK(!keycore_presence_begin(f.now,30000));
	++generation; CHECK(!keycore_presence_begin(f.now,30000));
	generation=0; f.run(40); CHECK(!keycore_presence_begin(f.now,30000));
}
}
extern "C" std::uint32_t keycore_usb_generation(){ return generation; }
bool tud_mounted(){ return mounted; }
bool tud_suspended(){ return suspended; }
int main(){
	CHECK(!keycore_presence_begin(0,30000));
	approval(); interruption(); mapping();
	std::cout<<"SSS44 local approval, cancellation and read-only configuration PASS\n";
}
