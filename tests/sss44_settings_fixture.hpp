#pragma once
#include "sss44_history_fixture.hpp"
#include "../keycore/examples/sss44/settings_keyboard.hpp"

namespace settings_test {
using namespace fg_history;
using Packet=ConfigPacket;
using State=SaveState;
struct Pins {
	Keys down{};
	std::size_t row=4;
	void select(unsigned pin){ row=std::find(Rows,Rows+4,pin)-Rows; CHECK(row<4); }
	void release(unsigned pin){ CHECK(row<4 && Rows[row]==pin); row=4; }
	bool low(unsigned pin){
		const auto col=std::size_t(std::find(Cols,Cols+6,pin)-Cols);
		CHECK(row<4 && col<6 && row*6+col<Count);
		return down[row*6+col];
	}
};
// 1フレームずつ運ぶ双方向模擬線。Armでもヒープを要求しない。
struct Wire {
	enum class ReadResult { Empty, Byte, Fault };
	Wire* peer=nullptr;
	std::array<Byte,32> buf{};
	std::size_t start=0,end=0,left=0;
	bool connected=true,fault=false;
	bool beginTx(std::size_t n){
		if(left || start!=end){ return false; }
		CHECK(!peer->left && n<=peer->buf.size());
		left=n; return true;
	}
	bool write(Byte b){
		CHECK(left);
		if(connected){
			CHECK(peer->end<peer->buf.size());
			peer->buf[peer->end++]=b;
		}
		--left; return true;
	}
	bool drained(){ return !left; }
	void abort(){ start=end=left=0; }
	ReadResult read(Byte& b){
		if(fault){ fault=false; start=end=0; return ReadResult::Fault; }
		if(start==end){ return ReadResult::Empty; }
		b=buf[start++];
		if(start==end){ start=end=0; }
		return ReadResult::Byte;
	}
};
struct Hardware:Device {
	SettingsObservation observation{0,{1,0},true,true,true,true};
	SettingsPause proof{true,true,true,true,true,true,true,true,true};
	unsigned stops=0,restarts=0,faultStop=0,failResume=0;
	bool paused=false;
	void (*inside)()=nullptr;
	explicit Hardware(Memory& m):Device{m}{}
	SettingsObservation observe() const{ return observation; }
	bool pause(SettingsPause& out){
		CHECK(occupied && !paused);
		if(++stops==faultStop){ return false; }
		paused=true; out=proof;
		if(inside){ inside(); }
		return true;
	}
	bool resume(){
		CHECK(paused && occupied);
		paused=false; return ++restarts!=failResume;
	}
	bool erase(std::size_t addr,std::size_t n){ CHECK(paused); return Device::erase(addr,n); }
	bool program(std::size_t addr,const Byte* bytes,std::size_t n){
		CHECK(paused); return Device::program(addr,bytes,n);
	}
};
struct Model;
static Model* current=nullptr;
static PresenceInput readLocal();
constexpr Byte Interface=2;
inline Packet saveRequest(Word id,Word flags=1,Byte op=9){
	Packet p{1,op};
	imageWrite32(p.data()+4,AuthBoardId); imageWrite32(p.data()+8,id); imageWrite32(p.data()+12,flags);
	return p;
}
inline Packet query(Word id){ return saveRequest(id,0,10); }
inline Packet change(Byte usage){
	Packet p{1,3}; write16(p.data()+4,KeyCount-1); p[6]=4; p[8]=usage; return p;
}
struct Model {
	Hardware hw;
	SettingsObservation& e;
	Pins local,remote;
	Wire tx,rx;
	SettingsKeyboard<Wire,Hardware> board;
	Scanner scan;
	Right<Wire> right{rx};
	unsigned reports=0,executions=0;
	bool ack=true;
	Byte seq=0;
	explicit Model(Memory& m):hw(m),e(hw.observation),board(tx,0xfffffffcu,hw,17,Interface){
		CHECK(!current);
		tx.peer=&rx; rx.peer=&tx;
		current=this;
		CHECK(board.boot(readLocal) && !board.boot(readLocal));
	}
	~Model(){ keycore_presence_end(); current=nullptr; }
	void run(unsigned steps){
		while(steps--){
			++e.now;
			board.step(local);
			scan.scan(remote,e.now); right.step(e.now,scan);
			if(e.keyboardReady && board.pending()){
				const auto r=*board.pending();
				board.accepted();
				if(!(r==Report{})){ ++reports; }
				if(ack){
					Byte raw[8]={r.mods};
					std::copy(r.keys.begin(),r.keys.end(),raw+2);
					board.complete(raw,sizeof(raw));
				}
			}
			const auto writes=hw.steps;
			if(board.execute()){ ++executions; }
			CHECK(hw.steps-writes<=1 && !hw.occupied && !hw.paused);
		}
	}
	void pair(unsigned a,unsigned b,unsigned hold=3020){
		run(32); local.down[a]=local.down[b]=true; run(hold);
		local.down[a]=local.down[b]=false; run(32);
	}
	void release(){
		for(unsigned i=0;i<25 && board.waiting();++i){ run(1); }
	}
	void setup(bool get){
		const UsbControlRequest set{0x21,9,0x0300,Interface,16},read{0xa1,1,0x0300,Interface,16};
		++e.epoch.setup; board.setup(e.epoch,get?read:set);
	}
	void set(const Packet& p){
		setup(false);
		board.transfer(0,true,16);
		board.transfer(0x80,true,0);
		CHECK(board.received(p.data(),p.size()));
	}
	Packet get(bool complete=true){
		setup(true);
		Packet out{};
		CHECK(board.send(out.data(),out.size())==out.size());
		if(complete){ board.transfer(0x80,true,16); board.transfer(0,true,0); }
		return out;
	}
	Packet request(Packet p,bool complete=true){
		release(); p[2]=++seq;
		const auto writes=hw.steps,enters=hw.enters;
		set(p);
		const auto out=get(complete);
		CHECK(out[0]==1 && out[1]==p[1] && out[2]==p[2]);
		CHECK(writes==hw.steps && enters==hw.enters);
		return out;
	}
	void unlock(){
		run(105); reports=0; pair(0,5);
		auto r=request({1,17});
		CHECK(r[4] && r[5] && !r[6] && !r[3]);
		pair(12,17); r=request({1,17});
		CHECK(r[4] && !r[5] && r[6] && !r[3] && !reports);
	}
	void reserve(Word id,Word flags=1){
		auto r=request(saveRequest(id,flags));
		CHECK(!r[3] && r[12]==1 && imageRead32(r.data()+4)==AuthBoardId && imageRead32(r.data()+8)==id);
	}
	State status(Word id){
		auto r=request(query(id));
		CHECK(!r[3] && imageRead32(r.data()+8)==id);
		return static_cast<State>(r[12]);
	}
	State finish(Word id){
		for(unsigned i=0;i<115;++i){
			const auto state=status(id);
			if(state!=State::Pending){ return state; }
			run(4);
		}
		CHECK(false); return State::Idle;
	}
	Byte read(){
		Packet p{1,2}; write16(p.data()+4,KeyCount-1); p[6]=4;
		const auto r=request(p); CHECK(!r[3]); return r[8];
	}
};
static PresenceInput readLocal(){ CHECK(current); return current->board.input(); }
}
extern "C" std::uint32_t keycore_usb_generation(){
	return settings_test::current?settings_test::current->e.epoch.generation:0;
}
bool tud_mounted(){ return settings_test::current && settings_test::current->e.online; }
bool tud_suspended(){ return false; }
