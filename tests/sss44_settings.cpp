#include <cstdlib>
#include <iostream>
#include <memory>
#include <string>
#define CHECK(x) do { if(!(x)){ std::cerr<<__FILE__<<":"<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
#include "sss44_settings_fixture.hpp"

namespace {
using namespace settings_test;
void save(){
	Memory data; data.fill(255);
	{
		Model f(data); f.unlock();
		CHECK(!f.request(change(61))[3] && f.read()==61);
		CHECK(f.request({1,20})[4]==1);
		f.reserve(1); f.run(200);
		CHECK(!f.hw.steps && !f.executions && f.request({1,17})[5]);
		f.pair(12,17);
		CHECK(f.finish(1)==State::Saved);
		CHECK(f.hw.steps==85 && f.hw.restarts==85 && f.executions==106 && !f.reports);
		auto h=f.request({1,20});
		CHECK(h[4]==3 && h[8]==1 && imageRead32(h.data()+12)==1);
	}
	{
		Model f(data); f.unlock();
		CHECK(f.read()==61);
		f.reserve(1); f.pair(12,17);
		CHECK(f.finish(1)==State::Unchanged && !f.hw.steps && f.executions==1);
	}
	std::cout<<"FG16 approval, EP0, split, 106 stages and reboot PASS\n";
}
void transfers(){
	const UsbControlEpoch current{7,91},stale{7,90},previous{6,91};
	for(bool get:{false,true}){
		for(unsigned code=0;code<=25;++code){
			SettingsControl c(Interface,AuthBoardId);
			UsbControlRequest r=get?UsbControlRequest{0xa1,1,0x0300,Interface,16}:UsbControlRequest{0x21,9,0x0300,Interface,16};
			auto reply=saveRequest(8,1,9);
			auto processed=current;
			switch(code){
			case 1: ++r.type; break;
			case 2: ++r.request; break;
			case 3: ++r.value; break;
			case 4: ++r.index; break;
			case 5: --r.length; break;
			case 6: ++r.length; break;
			case 7: processed=stale; break;
			case 8: processed=previous; break;
			case 9: reply[0]=2; break;
			case 10: reply[1]=17; break;
			case 11: reply[3]=1; break;
			case 12: reply[4]^=1; break;
			case 13: reply[8]++; break;
			case 14: reply[12]=2; break;
			case 15: reply[15]=1; break;
			default: break;
			}
			c.setup(processed,current,r);
			if(code==16){ c.setup(current,current,r); }
			const auto n=code==17?15:16;
			if(get){ c.reply(current,reply.data(),n,8); }
			Byte data=get?0x80:0,ack=get?0:0x80;
			if(code==18){ std::swap(data,ack); }
			if(code!=19){ c.transfer(code==20?stale:current,data,code!=21,code==22?15:16); }
			c.transfer(current,0x81,true,8);
			if(code!=23){ c.transfer(current,ack,code!=24,code==25?1:0); }
			const bool expected=!code || (!get && code>=9 && code<=15);
			if(get){
				CHECK(c.claim(current,8)==expected && c.claimed(current,8)==expected);
				CHECK(!c.claimed(current,9) && !c.claimed(stale,8) && !c.claimed(previous,8));
				CHECK(!c.claim(current,8));
			}else{ CHECK(c.receive(current,n)==expected && !c.receive(current,n)); }
			c.reset();
			CHECK(!c.claimed(current,8) && !c.receive(current,16));
		}
	}
	std::cout<<"EP0: 52 request, data and status checks PASS\n";
}
void receipts(){
	Memory data; data.fill(255);
	Model f(data);
	f.run(110);
	CHECK(f.request({1,20})[3]==4 && f.request(saveRequest(1))[12]==4);
	f.unlock();
	CHECK(f.request(saveRequest(1))[3]==2);
	CHECK(f.request(query(2))[3]==8);
	CHECK(f.request(saveRequest(2,3))[3]==2 && f.request(saveRequest(2,1,10))[3]==2);
	CHECK(f.request(saveRequest(0))[3]==2);
	auto wrong=saveRequest(2); wrong[4]^=1;
	CHECK(f.request(wrong)[3]==2);
	CHECK(!f.request(change(70))[3]);
	f.reserve(2);
	CHECK(f.request(change(71))[3]==5 && f.request(saveRequest(3))[3]==5);
	CHECK(f.request(saveRequest(2))[3]==2 && f.request(query(3))[3]==8);
	f.pair(12,17);
	CHECK(!f.hw.steps && !f.executions && f.read()==70);
	CHECK(f.request(query(2),false)[12]==1);
	f.run(5); CHECK(!f.executions);
	f.board.transfer(0x80,true,16);
	f.run(5); CHECK(!f.executions);
	f.board.transfer(0,true,0);
	f.run(60); CHECK(f.executions==1 && !f.hw.steps);
	f.request(query(2)); ++f.e.epoch.setup;
	f.run(50); CHECK(f.executions==1);
	f.request(query(2)); f.e.usbIdle=false;
	f.run(40); CHECK(f.executions==1);
	f.e.usbIdle=true; f.run(40);
	CHECK(f.executions==2 && f.hw.steps==1 && !f.board.beginFido());
	CHECK(!f.request({1,18})[3] && f.status(2)==State::Denied);
	f.unlock();
	CHECK(f.request(saveRequest(2,0))[3]==2 && f.status(2)==State::Denied);
	f.reserve(3);
	f.e.online=false; f.run(3); ++f.e.epoch.generation;
	f.e.online=true; f.run(100);
	CHECK(f.request(query(3))[3]==8 && !f.request({1,17})[4] && f.hw.steps==1);
	f.unlock();
	f.reserve(1,0); f.pair(12,17);
	CHECK(f.finish(1)==State::Saved && f.hw.steps==86);
	std::cout<<"Receipts: stale, concurrent, incomplete, delayed, single use, locked and reconnected PASS\n";
}
void guards(){
	for(unsigned code=0;code<16;++code){
		Memory data; data.fill(255);
		Model f(data); f.unlock();
		CHECK(!f.request(change(60))[3]);
		f.reserve(1);
		switch(code){
		case 0: f.remote.down[12]=f.remote.down[17]=true; break;
		case 1: f.local.down[ApprovalKey]=true; break;
		case 2: f.local.down[0]=f.local.down[5]=true; break;
		case 3: f.e.authIdle=false; break;
		case 4: f.e.keyboardReady=false; break;
		case 5: f.tx.fault=true; break;
		case 6: f.rx.connected=false; break;
		case 7: f.e.now+=6; break;
		case 8: f.e.now-=5; break;
		case 9: f.pair(12,17,2750); f.local.down[4]=true; break;
		case 10: f.local.down[12]=true; f.run(160); f.local.down[17]=true; break;
		case 11: f.local.down[12]=f.local.down[17]=true; f.run(1200); f.local.down[2]=true; break;
		case 12:
			CHECK(f.board.beginFido() && !f.board.beginFido());
			CHECK(keycore_presence_begin(f.e.now,6000)); f.run(76);
			f.local.down[ApprovalKey]=true; f.run(1100); f.local.down[ApprovalKey]=false;
			break;
		case 13: f.run(30001); break;
		case 14: f.run(27400); f.pair(12,17); break;
		case 15: f.run(30); f.local.down[12]=f.local.down[17]=true; f.run(3060);
			CHECK(!f.executions); f.local.down[4]=true; break;
		}
		f.run(80);
		if(code==12){ keycore_presence_end(); CHECK(f.board.endFido()); }
		f.remote.down=f.local.down={};
		f.run(70);
		CHECK(!f.hw.steps && !f.executions);
		CHECK(f.status(1)==(code==13 || code==14?State::Expired:State::Denied));
	}
	Memory data; data.fill(255);
	Model f(data); f.unlock();
	f.local.down[12]=f.local.down[17]=true; f.run(30);
	CHECK(f.request(saveRequest(1))[12]==5);
	f.local.down={}; f.run(40);
	CHECK(!f.request(change(70))[3]);
	f.reserve(2); f.run(30);
	f.local.down[12]=f.local.down[17]=true; f.run(3100);
	CHECK(!f.executions && !f.hw.steps);
	f.local.down={}; f.run(45);
	CHECK(f.executions==1 && !f.hw.steps);
	CHECK(f.status(2)==State::Pending); f.run(12);
	CHECK(f.hw.steps==1);
	f.remote.down[8]=true; f.run(40);
	CHECK(f.status(2)==State::Denied && f.hw.steps==1);
	std::cout<<"Input: 16 cancellations, pre-held, release, FIDO, deadlines, late child input PASS\n";
}
void stop(){
	for(unsigned code=0;code<22;++code){
		Memory data; data.fill(255);
		Model f(data); f.unlock();
		f.reserve(1); f.pair(12,17);
		CHECK(f.executions==1 && !f.hw.steps);
		auto& hw=f.hw;
		auto& h=hw.proof;
		switch(code){
		case 0: h.mutex=false; break;
		case 1: h.authIdle=false; break;
		case 2: h.core1Parked=false; break;
		case 3: h.dmaStopped=false; break;
		case 4: h.irqMasked=false; break;
		case 5: h.ramReady=false; break;
		case 6: h.xipReady=false; break;
		case 7: h.usbIdle=false; break;
		case 8: h.inputsReleased=false; break;
		case 9: hw.faultStop=1; break;
		case 10: hw.inside=[](){ current->e.epoch.setup++; }; break;
		case 11: hw.inside=[](){ current->e.usbIdle=false; }; break;
		case 12: hw.inside=[](){ current->e.authIdle=false; }; break;
		case 13: hw.inside=[](){ current->e.now+=6; }; break;
		case 14: hw.inside=[](){ current->hw.actual.firmwareEnd++; }; break;
		case 15: hw.inside=[](){ current->hw.actual.secureWrite=false; }; break;
		case 16: hw.inside=[](){ CHECK(!current->board.beginFido()); }; break;
		case 17: hw.inside=[](){ CHECK(!current->board.execute()); }; break;
		case 18: hw.inside=[](){ current->board.step(current->local); }; break;
		case 19: hw.inside=[](){ current->board.transfer(0,true,0); }; break;
		case 20: hw.failResume=1; break;
		case 21: hw.failResume=85; break;
		}
		CHECK(f.status(1)==State::Pending); f.run(10);
		if(code==21){ CHECK(f.finish(1)==State::CommitUncertain && f.board.halted() && hw.steps==85); }
		else{
			CHECK(f.status(1)==State::StorageError && hw.steps==(code==20?1u:0u));
			CHECK(f.board.halted()==(code==20));
		}
		CHECK(hw.stops && !hw.occupied && !hw.paused && hw.restarts==hw.stops-(code==9?1u:0u));
	}
	std::cout<<"Shared Flash: 22 stop, recheck, restore and reentry cases PASS\n";
}
void commands(){
	Memory data; data.fill(255);
	Model f(data); f.unlock();
	f.reserve(1); f.pair(12,17); CHECK(f.finish(1)==State::Saved);
	const auto saved=data;
	Packet begin{1,27},part{1,28},end{1,29};
	CHECK(f.request(part)[3]==2);
	CHECK(!f.request(begin)[3]);
	Packet wrong=part; wrong[4]=8;
	CHECK(f.request(wrong)[3]==2 && f.request(part)[3]==2);
	CHECK(!f.request(begin)[3] && !f.request(part)[3]);
	CHECK(f.request(saveRequest(2,2))[12]==8);
	CHECK(!f.request(begin)[3] && !f.request(end)[3] && f.request(part)[3]==2);
	CHECK(!f.request(begin)[3] && f.request(saveRequest(3))[3]==2);
	CHECK(!f.request(begin)[3]); f.run(30000); CHECK(f.request(part)[3]==2);
	CHECK(!f.request(begin)[3]); f.local.down[2]=true; f.run(8); f.local.down={}; f.run(70);
	CHECK(f.request(part)[3]==2 && saved==data);
	Packet tx{1,5};
	imageWrite32(tx.data()+4,AuthBoardId); imageWrite32(tx.data()+8,896);
	CHECK(!f.request(tx)[3] && f.request(saveRequest(3))[3]==5 && f.request(begin)[3]==4);
	CHECK(!f.request({1,8})[3]);
	std::array<Byte,48> command{1,0,0,0,6,7,3};
	auto send=[&](){
		CHECK(!f.request(begin)[3]);
		for(unsigned offset=0;offset<48;offset+=8){
			imageWrite32(part.data()+4,offset);
			std::copy_n(command.data()+offset,8,part.data()+8);
			CHECK(!f.request(part)[3]);
		}
	};
	send(); f.reserve(3,2);
	CHECK(f.request({1,20})[5]==3 && f.request(begin)[3]==4);
	f.pair(12,17);
	CHECK(f.finish(3)==State::Saved && f.request({1,20})[5]==7);
	send();
	CHECK(f.request(saveRequest(4,2))[12]==8);
	f.release(); f.set({1,17}); f.e.authIdle=false;
	const auto status=f.get();
	CHECK(!status[4] && !status[6] && !imageRead32(status.data()+8));
	f.e.authIdle=true; f.unlock();
	f.set({1,21,0,0,2}); f.e.authIdle=false;
	const auto metadata=f.get();
	CHECK(metadata[3]==4 && std::all_of(metadata.begin()+4,metadata.end(),[](Byte b){ return !b; }));
	f.e.authIdle=true; f.unlock();
	f.reserve(5);
	f.setup(false); f.board.transfer(0,true,16);
	CHECK(!f.board.received(begin.data(),16));
	CHECK(!f.request({1,17})[4] && f.status(5)==State::Denied && f.hw.steps==170);
	std::cout<<"History requests: offsets, partial, cancel, overlap, resize, stale revision and permission loss PASS\n";
}
// 標準入力の試験命令と16 BのHIDパケットを分ける。物理入力の模擬命令は機器には存在しない。
int webhid(){
	Memory data; data.fill(255);
	std::unique_ptr<Model> model;
	auto restart=[&](){
		model.reset(); model.reset(new Model(data)); model->unlock();
	};
	restart();
	for(;;){
		const int command=std::cin.get();
		if(command==EOF){ break; }
		if(command=='P'){ model->pair(12,17); continue; }
		if(command=='R'){ restart(); continue; }
		CHECK(command=='H');
		Packet p{};
		CHECK(std::cin.read(reinterpret_cast<char*>(p.data()),p.size()));
		model->seq=static_cast<Byte>(p[2]-1u);
		const auto out=model->request(p);
		model->run(4);
		std::cout.write(reinterpret_cast<const char*>(out.data()),out.size()).flush();
	}
	CHECK(std::cin.eof());
	return 0;
}
}
int main(int argc,char** argv){
	if(argc==2 && std::string(argv[1])=="--webhid"){ return webhid(); }
	CHECK(argc==1);
	save(); transfers(); receipts(); guards(); stop(); commands();
}
