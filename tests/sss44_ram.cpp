#include "../keycore/examples/sss44/ram_keyboard.hpp"
#include <cstdlib>
#include <iostream>
#include <vector>
#include <string>
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
#include "split_test_wire.hpp"

namespace {
using namespace sss44;
using namespace keycore;
bool mounted=true,suspended=false;
std::uint32_t generation=1;
struct Pins {
	Keys down{};
	std::size_t row=4;
	void select(unsigned pin){ row=std::find(Rows,Rows+4,pin)-Rows; CHECK(row<4); }
	void release(unsigned pin){ CHECK(row<4 && Rows[row]==pin); row=4; }
	bool low(unsigned pin){
		auto col=std::size_t(std::find(Cols,Cols+6,pin)-Cols);
		CHECK(row<4 && col<6 && row*6+col<Count);
		return down[row*6+col];
	}
};
struct Fixture;
Fixture* current=nullptr;
PresenceInput readPins();
struct Fixture {
	Pins local,remote;
	SplitTestWire tx,rx;
	RamKeyboard<SplitTestWire> board{tx,0xfffffffcu};
	Scanner scan;
	Right<SplitTestWire> right{rx};
	std::uint32_t now=0xffffff80u;
	bool authIdle=true,ready=true,ack=true;
	std::uint8_t id=0;
	int result=0;
	std::vector<Report> sent;
	Fixture(){
		current=this; mounted=true; suspended=false; generation=1;
		tx.peer=&rx; rx.peer=&tx;
		CHECK(board.configure(readPins));
	}
	~Fixture(){ keycore_presence_end(); current=nullptr; }
	bool online() const{ return mounted && !suspended; }
	void run(unsigned steps){
		while(steps--){
			++now; board.step(local,now,online(),generation,authIdle,ready);
			scan.scan(remote,now); right.step(now,scan);
			if(presenceActive() && !result){ result=keycore_presence_poll(false,now); }
			if(ready && board.pending()){
				auto r=*board.pending();
				sent.push_back(r); board.accepted();
				if(!ack){ continue; }
				std::uint8_t raw[8]={r.mods};
				std::copy(r.keys.begin(),r.keys.end(),raw+2);
				board.complete(raw,sizeof(raw));
			}
		}
	}
	bool pressed(std::uint8_t usage) const{
		for(auto u:board.current().keys){ if(u==usage){ return true; } }
		return false;
	}
	bool emitted(std::uint8_t usage) const{
		for(auto& r:sent){ for(auto u:r.keys){ if(u==usage){ return true; } } }
		return false;
	}
	void pair(unsigned a,unsigned b,unsigned hold=3020){
		run(30); local.down[a]=local.down[b]=true; run(hold);
		local.down[a]=local.down[b]=false; run(30);
	}
	ConfigPacket request(ConfigPacket p,bool wait=true){
		p[2]=++id;
		if(wait && (p[1]==1 || p[1]==3 || p[1]==7 || p[1]==15)){
			for(unsigned i=0;i<24 && board.waiting(now);++i){ run(1); }
		}
		board.set(p.data(),p.size(),online(),generation,now,authIdle,ready);
		ConfigPacket r{};
		CHECK(board.get(r.data(),r.size(),online(),generation,now,authIdle)==16);
		CHECK(!board.get(r.data(),r.size(),online(),generation,now,authIdle));
		CHECK(r[0]==1 && r[1]==p[1] && r[2]==p[2]);
		return r;
	}
	void unlock(){
		run(105); sent.clear(); pair(0,5);
		auto r=request({1,17});
		CHECK(r[4] && r[5] && !r[6] && imageRead32(r.data()+8)<=30000);
		CHECK(!request({1,2})[3] && request({1,3,0,0,0,0,0,0,70})[3]==4);
		pair(12,17);
		r=request({1,17}); CHECK(r[4] && !r[5] && r[6] && imageRead32(r.data()+8)<=300000);
		r=request({1,1}); CHECK(r[4]==KeyCount && r[6]==Layers && r[8] && r[9]);
		CHECK(sent.empty());
	}
};
PresenceInput readPins(){ return current->board.input(current->now,current->online(),generation); }

void gestures(){
	Fixture f; f.local.down[0]=f.local.down[5]=true;
	f.run(3300); f.local.down={}; f.run(100);
	CHECK(!f.request({1,17})[4] && f.request({1,2})[3]==4);
	f.remote.down[0]=f.remote.down[5]=true;
	f.run(3100); f.remote.down={}; f.run(110);
	CHECK(!f.request({1,17})[4]);
	f.sent.clear(); f.pair(0,5,2800); CHECK(!f.request({1,17})[4] && f.sent.empty());
	f.local.down[0]=true; f.run(26); f.local.down[0]=false; f.run(26);
	CHECK(f.emitted(Usages[0]) && f.board.current()==Report{});
	f.unlock();
	CHECK(f.request({1,19})[4]==Entry.keys);
	auto edit=f.request({1,19,0,0,1});
	CHECK(imageRead32(edit.data()+4)==Edit.keys && edit[12]==2 && edit[13]==1);
	CHECK(f.request({1,19,0,0,2})[3]==2);
	CHECK(f.request({1,9})[3]==3);
	CHECK(!f.request({1,18})[3]); CHECK(!f.request({1,17})[4]);
}

ConfigPacket writeKey(unsigned index,std::uint8_t usage,std::uint8_t layer=0){
	ConfigPacket p{1,3}; write16(p.data()+4,static_cast<std::uint16_t>(index));
	p[6]=layer; p[8]=usage; return p;
}
struct Images {
	Action actions[KeyCount*Layers]{};
	DynamicKeymap map{actions,KeyCount,Layers};
	std::array<std::uint8_t,16+4*KeyCount*Layers> keys{};
	std::array<std::uint8_t,16+DanceRecordSize*DanceLimit> dance{};
	Images(){
		for(std::size_t i=0;i<Layers*KeyCount;++i){ actions[i]=i<KeyCount?key(Usages[i]):transparent(); }
		actions[1]=Action{61,0,1,true,false};
		actions[KeyCount+Count+1]=key(64,2);
		actions[KeyCount-1]=key(65);
		CHECK(saveKeymap(map,AuthBoardId,keys.data(),keys.size()));
		DanceEntry entries[DanceLimit]{};
		for(std::size_t i=0;i<DanceLimit;++i){
			auto& d=entries[i];
			d.key=static_cast<std::uint16_t>(i+3); d.binding.count=3; d.binding.term=160;
			d.binding.taps={key(92),key(93),key(94)}; d.binding.hold=key(97);
			d.binding.multiHoldMask=3; d.binding.multiHolds={key(95),key(96)};
		}
		CHECK(saveDanceImage(map,AuthBoardId,entries,DanceLimit,dance.data(),dance.size()));
	}
};
ConfigPacket beginPacket(std::uint32_t size,bool dance){
	ConfigPacket p{1,5}; if(dance){ p[1]=13; }
	imageWrite32(p.data()+4,AuthBoardId); imageWrite32(p.data()+8,size); return p;
}
template<class Image> void stage(Fixture& f,const Image& image,bool dance){
	auto p=beginPacket(image.size(),dance);
	CHECK(!f.request(p)[3]);
	for(std::size_t pos=0;pos<image.size();pos+=8){
		p={1,6}; if(dance){ p[1]=14; }
		imageWrite32(p.data()+4,pos); std::copy_n(image.data()+pos,8,p.data()+8);
		f.run(2); CHECK(!f.request(p)[3]);
	}
}
void layers(){
	Fixture f; f.unlock(); Images images;
	for(unsigned k=0;k<KeyCount;++k){
		const auto keyId=static_cast<std::uint8_t>(k);
		CHECK(!f.request(writeKey(k,keyId+80))[3]);
		auto& pins=k<Count?f.local:f.remote;
		pins.down[k%Count]=true; f.run(40);
		CHECK(f.pressed(keyId+80)); CHECK(f.request(writeKey(k,73))[3]==5);
		pins.down[k%Count]=false; f.run(48); CHECK(f.board.current()==Report{});
	}
	stage(f,images.keys,false); CHECK(!f.request({1,7})[3]);
	CHECK(f.request({1,7})[3]==8);
	f.local.down[1]=true; f.run(12); f.local.down[1]=false; f.run(15);
	CHECK(f.emitted(61) && f.board.current()==Report{});
	f.local.down[1]=true; f.run(204); f.remote.down[1]=true; f.run(42);
	CHECK(f.pressed(64) && f.board.current().mods==2);
	f.local.down[1]=false; f.run(12); CHECK(f.pressed(64));
	f.remote.down[1]=false; f.run(42); CHECK(f.board.current()==Report{});
	stage(f,images.dance,true); CHECK(!f.request({1,15})[3]);
	auto info=f.request({1,11});
	CHECK(imageRead32(info.data()+4)==images.dance.size() && imageRead32(info.data()+8)==DanceLimit);
	for(unsigned i=0;i<images.dance.size();i+=8){
		ConfigPacket p{1,12}; imageWrite32(p.data()+4,i); auto r=f.request(p);
		CHECK(!r[3] && std::equal(r.begin()+8,r.end(),images.dance.begin()+i));
	}
	for(unsigned count=1;count<=3;++count){
		f.sent.clear();
		for(unsigned i=0;i<count;++i){
			f.local.down[4]=true; f.run(15); f.local.down[4]=false; f.run(15);
		}
		if(count<3){ CHECK(f.request(writeKey(2,4))[3]==5); }
		f.run(180); CHECK(f.emitted(91+count) && f.board.current()==Report{});
	}
	f.local.down[6]=true; f.run(20); f.local.down[6]=false; f.run(20);
	f.local.down[6]=true; f.run(170); CHECK(f.pressed(95));
	f.local.down[6]=false; f.run(21); CHECK(f.board.current()==Report{});
	// 通信の途絶では解放後に保留されている右側のタップも取消す。
	f.sent.clear();
	f.remote.down[5]=true; f.run(31); f.remote.down[5]=false; f.run(31);
	f.rx.disconnected=true; f.run(255);
	CHECK(!f.emitted(92) && f.board.current()==Report{} && !f.request({1,17})[4]);
}
void cancellation(){
	Images images;
	for(int which=0;which<12;++which){
		Fixture f; f.unlock(); stage(f,images.keys,false);
		switch(which){
		case 0: f.local.down[3]=true; f.run(1); break;
		case 1: f.remote.down[4]=true; f.run(30); break;
		case 2: ++generation; f.run(1); break;
		case 3: suspended=true; f.run(1); suspended=false; f.run(1); break;
		case 4: f.run(30000); break;
		case 5: f.tx.fault=true; f.run(24); break;
		case 6: f.authIdle=false; f.run(1); f.authIdle=true; break;
		case 7: f.ready=false; f.run(1); f.ready=true; break;
		case 8: f.now+=6; break;
		case 9: CHECK(!f.request({1,18})[3]); break;
		case 10: f.board.set(nullptr,0,true,generation,f.now,true,true); break;
		case 11: f.board.lock(); break;
		}
		CHECK(f.request({1,7})[3]!=0);
		f.local.down={}; f.remote.down={}; f.run(120);
		if(!f.request({1,17})[4]){ f.unlock(); }
		CHECK(f.request({1,2,0,0,43})[8]==Usages[43]);
	}
	Fixture f; f.unlock();
	auto wrong=beginPacket(images.keys.size(),false); wrong[4]^=1; CHECK(f.request(wrong)[3]==2);
	images.dance.back()^=1; stage(f,images.dance,true); CHECK(f.request({1,15})[3]==2);
	CHECK(imageRead32(f.request({1,11}).data()+4)==16);
	images.keys[50]^=1; stage(f,images.keys,false); CHECK(f.request({1,7})[3]==2);
	CHECK(f.request({1,2,0,0,43})[8]==Usages[43]);
	f.run(300000); CHECK(!f.request({1,17})[4] && f.request(writeKey(4,66))[3]==4);
}
void transport(){
	Fixture f; f.unlock();
	f.ack=false; f.local.down[9]=true; f.run(9);
	f.local.down[9]=false; f.run(20); CHECK(f.request(writeKey(2,65))[3]==5);
	// 送信依頼や別レポートの完了を全解放報告の証拠としない。
	const std::uint8_t other[8]={};
	f.board.complete(other,sizeof(other)); CHECK(f.request(writeKey(2,65))[3]==5);
	f.run(1); CHECK(f.request(writeKey(2,65))[3]==5);
	f.ack=true; f.board.complete(other,sizeof(other)); f.run(7);
	CHECK(!f.request(writeKey(2,65))[3]);
	for(unsigned i=0;i<40 && !f.board.waiting(f.now);++i){ f.run(1); }
	CHECK(f.board.waiting(f.now) && f.request(writeKey(2,70),false)[3]==5);
	CHECK(f.request({1,2,0,0,2})[8]==65);
	auto w=writeKey(2,71); ConfigPacket r{};
	f.board.set(w.data(),w.size(),true,generation,f.now,true,true);
	f.board.set(w.data(),w.size(),true,generation,f.now,true,true);
	CHECK(f.board.get(r.data(),16,true,generation,f.now,true)==16 && r[3]==5);
	f.board.set(w.data(),w.size(),true,generation,f.now,true,true);
	CHECK(!f.board.get(r.data(),16,true,generation+1,f.now,true));
	CHECK(f.request({1,2})[3]==4);
}
void presence(){
	Fixture f; f.unlock(); Images images;
	stage(f,images.dance,true); CHECK(!f.request({1,15})[3]);
	f.local.down[ApprovalKey]=true; f.run(18); f.local.down[ApprovalKey]=false; f.run(15);
	f.sent.clear(); CHECK(keycore_presence_begin(f.now,30000)); f.run(32);
	CHECK(f.request({1,2})[3]==4);
	f.remote.down[ApprovalKey]=true; f.run(1100); CHECK(!f.result);
	f.remote.down[ApprovalKey]=false; f.run(60); f.sent.clear();
	f.pair(0,5); f.pair(12,17);
	CHECK(!f.result && !f.request({1,17})[4]);
	f.sent.clear(); f.local.down[ApprovalKey]=true; f.run(1100);
	f.local.down[ApprovalKey]=false; f.run(35);
	CHECK(f.result==1 && f.sent.empty()); keycore_presence_end_at(0,f.now);
	f.run(500); CHECK(f.sent.empty() && !f.request({1,17})[4]);
}
void boundaries(){
	Fixture f; f.run(100);
	// 同時押し窓の外、他キー混入、走査途絶、モード変更前からの押下は使えない。
	f.local.down[5]=true; f.run(151); f.local.down[0]=true; f.run(3020);
	CHECK(!f.request({1,17})[4]); f.local.down={}; f.run(60);
	f.local.down[3]=true; f.pair(0,5); f.local.down={}; f.run(60);
	CHECK(!f.request({1,17})[4]);
	f.local.down[0]=f.local.down[5]=true; f.run(2800); f.now+=8; f.run(3500);
	CHECK(!f.request({1,17})[4]); f.local.down={}; f.run(60);
	f.pair(0,5); CHECK(f.request({1,17})[5]); f.run(30000);
	CHECK(!f.request({1,17})[4]); f.pair(12,17); CHECK(!f.request({1,17})[6]);
	f.local.down[0]=true; f.run(30); f.local.down[5]=true; f.run(3100);
	CHECK(f.request({1,17})[5]);
	f.local.down[0]=f.local.down[5]=false; f.local.down[12]=f.local.down[17]=true; f.run(3100);
	CHECK(!f.request({1,17})[6]); f.local.down={}; f.run(60);
	f.pair(12,17); CHECK(f.request({1,17})[6]);
	const auto left=imageRead32(f.request({1,17}).data()+8);
	f.pair(12,17); CHECK(imageRead32(f.request({1,17}).data()+8)<left-3000);
	// 取引を開始しても確定時の実際の全解放を省略しない。
	Images images; stage(f,images.keys,false);
	for(unsigned i=0;i<30 && !f.board.waiting(f.now);++i){ f.run(1); }
	CHECK(f.board.waiting(f.now) && f.request({1,7},false)[3]==5);
	f.run(25); CHECK(f.request({1,7})[3]==8);
	CHECK(f.request({1,2,0,0,43})[8]==Usages[43]);
	CHECK(f.request({1,3,0,0,0,0,0,0,0xe0})[3]==2);
	for(unsigned n=0;n<16;++n){
		auto request=writeKey(1,70); ConfigPacket r{};
		f.board.set(request.data(),n,true,generation,f.now,true,true);
		CHECK(!f.board.get(r.data(),16,true,generation,f.now,true));
		CHECK(f.request({1,2,0,0,1})[8]==Usages[1]);
	}
	// 右の古い情報で通常のローカル入力を承認操作として捕捉しない。
	f.rx.disconnected=true; f.run(140); f.sent.clear();
	f.pair(0,5); CHECK(!f.request({1,17})[4] && f.emitted(Usages[0]) && f.emitted(Usages[5]));
}
// オンライン設定画面との相互運用試験。テスト用プロセスの標準入出力だけを使う。
int webhid(){
	Fixture f;
	f.unlock();
	ConfigPacket p{};
	while(std::cin.read(reinterpret_cast<char*>(p.data()),p.size())){
		f.run(1+p[2]%4);
		if(p[1]==1 || p[1]==3 || p[1]==7 || p[1]==15){
			for(unsigned i=0;i<24 && f.board.waiting(f.now);++i){ f.run(1); }
		}
		f.board.set(p.data(),p.size(),true,generation,f.now,true,true);
		f.run(2);
		ConfigPacket r{};
		CHECK(f.board.get(r.data(),r.size(),true,generation,f.now,true)==r.size());
		std::cout.write(reinterpret_cast<const char*>(r.data()),r.size()).flush();
	}
	CHECK(std::cin.eof() && !std::cin.gcount());
	return 0;
}
}
extern "C" std::uint32_t keycore_usb_generation(){ return generation; }
bool tud_mounted(){ return mounted; }
bool tud_suspended(){ return suspended; }
int main(int argc,char** argv){
	if(argc==2 && std::string(argv[1])=="--webhid"){ return webhid(); }
	CHECK(argc==1);
	gestures(); layers(); cancellation(); transport(); presence(); boundaries();
	std::cout<<"SSS44 RAM evaluation PASS\n";
}
