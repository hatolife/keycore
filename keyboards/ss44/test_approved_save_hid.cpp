#include "config_approval_flow.hpp"
#include "local_capture.hpp"
#include "approval_feature.hpp"
#include <approved_save_hid.hpp>
#include <usb_save_events.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
using namespace ss44;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using S=SaveState;
using R=SaveReadiness;
constexpr std::size_t Actions=44*5;
struct MasterFixture {
	LocalCapture<22> capture;
	LocalPhysicalInput<22> physical;
	std::array<Debounce,22> states{};
	std::uint32_t mask=0,normal=0;
	void requestLocalCapture(std::uint32_t value){ physical.reset(); mask=value; capture.request(value); }
	void scan(std::uint32_t now,std::uint32_t raw){
		capture.begin(now);
		for(unsigned i=0;i<states.size();++i){ const auto bit=1u<<i; if(states[i].update((raw&bit)!=0,now,5) && capture.forward({i,states[i].stable,now})){ if(states[i].stable){ normal|=bit; }else{ normal&=~bit; } } }
		physical.capture(now,states); LocalPhysicalSample sample; CHECK(physical.take(sample)); if(capture.finish(sample)){ physical.capture(now,states); }
	}
	bool takeLocalPhysical(std::uint32_t now,LocalPhysicalSample& out){ out={}; LocalPhysicalSample sample; if(!physical.take(sample) || now-sample.now>5){ return false; } out=sample; return true; }
};
struct Flash {
	std::array<std::array<std::uint8_t,4096>,2> bytes{};
	unsigned writes=0;
	bool failCommit=false;
	Flash(){ for(auto& slot:bytes){ slot.fill(0xff); } }
	bool read(unsigned slot,std::size_t off,std::uint8_t* out,std::size_t n){ CHECK(slot<2 && off+n<=4096); std::copy_n(bytes[slot].data()+off,n,out); return true; }
	bool erase(unsigned slot){ CHECK(slot<2); bytes[slot].fill(0xff); ++writes; return true; }
	bool program(unsigned slot,std::size_t off,const std::uint8_t* in,std::size_t n){ CHECK(slot<2 && off+n<=4096 && n==256); for(std::size_t i=0;i<n;++i){ CHECK(bytes[slot][off+i]==0xff); bytes[slot][off+i]=in[i]; } ++writes; return !(failCommit && in[0]=='C' && in[1]=='M' && in[2]=='I' && in[3]=='T'); }
};
struct Store {
	KeymapStore<Actions,256,Flash> store;
	explicit Store(Flash& f):store(f,7){}
	bool stagedPending() const{ return store.pending(); }
	StagedStoreResult stagedState() const{ return store.stagedState(); }
	void abortStagedSave(){ store.abortSave(); }
	template<class Guard> StagedStoreResult beginStagedSave(const DynamicKeymap& m,bool allowed,bool idle,Guard g){ if(!g()){ return StagedStoreResult::Denied; } return store.beginSave(m,allowed,idle); }
	template<class Guard> StagedStoreResult advanceStagedSave(const DynamicKeymap& m,Guard g){ return store.advanceSave(m,g); }
};
struct Current {
	ApprovedSaveEvidence e{{1,1,true},0,R::Ready,false};
	bool advancing=false;
	ApprovedSaveEvidence operator()(){ if(advancing){ ++e.now; } return e; }
};
struct Fixture {
	MasterFixture master; Flash flash; Store store{flash}; Action a[Actions]{},b[Actions]{}; DynamicKeymap map{a,44,5},restored{b,44,5};
	ConfigApprovalFlow<MasterFixture,Actions,Store> flow{master,map,store,7,{ConfigGestureKind::Chord,3,0,150},0x3fffffu,1000};
	Current current; Configuration config{map,7}; KeymapTransaction<Actions> tx{map,7,30000}; UsbSaveEvents events;
	ApprovedSaveHid<Actions,Store,decltype(flow),Current,UsbSaveEvents> hid{config,tx,flow,current,events,7};
	Fixture(){ CHECK(map.set(4,43,key(4)) && store.store.save(map,true,true)==StoreResult::Ok); CHECK(map.set(4,43,key(9))); }
	bool scan(std::uint32_t raw){ auto& e=current.e; flow.beforeScan(e); master.scan(e.now,raw); const bool accepted=flow.afterScan(e); e.now+=5; return accepted; }
	void repeat(std::uint32_t raw,unsigned count){ for(unsigned i=0;i<count;++i){ CHECK(!scan(raw)); } }
	void gesture(){ repeat(0,7); CHECK(!scan(3)); CHECK(scan(3)); }
	void session(){ CHECK(hid.beginSession()); gesture(); CHECK(!flow.waiting() && !master.mask); repeat(0,3); CHECK(flow.mayEdit(current.e)); }
	ConfigPacket exchange(ConfigPacket p,bool finish=true){
		events.observe(true,false); CHECK(hid.set(p.data(),p.size()));
		const auto stamp=events.observe(true,false); events.setup(stamp,{0xa1,1,0x0300,3,16}); ConfigPacket r{};
		CHECK(hid.get(3,r.data(),r.size())==r.size() && r[0]==1 && r[1]==p[1]);
		events.transfer(stamp,0x80,true,16); if(finish){ events.transfer(stamp,0,true,0); } return r;
	}
	ConfigPacket request(unsigned op,unsigned token,bool finish=true){ ConfigPacket p{}; p[0]=1; p[1]=static_cast<std::uint8_t>(op); imageWrite32(p.data()+4,7); imageWrite32(p.data()+8,token); return exchange(p,finish); }
	void status(unsigned op,unsigned token,unsigned wire,bool finish=true){ const auto r=request(op,token,finish); CHECK(!r[3] && imageRead32(r.data()+4)==7 && imageRead32(r.data()+8)==token && r[12]==wire); }
	void edit(unsigned expected){ ConfigPacket p{}; p[0]=1; p[1]=3; write16(p.data()+4,43); p[6]=4; encodeAction(p.data()+8,key(11)); CHECK(exchange(p)[3]==expected); }
	bool step(){ return hid.executeChecked(true,[](std::uint32_t){ return true; }); }
	void approve(){ current.e.readiness=R::Waiting; gesture(); repeat(0,3); CHECK(!flow.waiting() && !master.mask && !master.normal); current.e.readiness=R::Ready; }
	void restore(unsigned usage){ KeymapStore<Actions,256,Flash> reader(flash,7); CHECK(reader.restore(restored) && b[Actions-1].usage==usage); }
};
void testHid(){
	Fixture f; const auto writes=f.flash.writes;
	f.status(9,1,4); f.status(10,1,4); CHECK(!f.step() && !f.master.mask); f.edit(4);
	f.session(); f.status(9,2,1); CHECK(f.flow.waiting() && !f.step() && f.flash.writes==writes);
	f.status(10,2,1); CHECK(!f.step()); f.edit(5); CHECK(f.a[Actions-1].usage==9); CHECK(f.request(9,3)[3]==5);
	f.approve(); f.status(10,2,1,false); CHECK(!f.step() && f.flash.writes==writes);
	f.status(10,2,1); CHECK(f.step() && !f.step() && f.flash.writes==writes); // 予約した下位Storeの開始だけを行う。
	f.status(10,2,1); CHECK(f.step() && f.flash.writes==writes+1); f.restore(4);
	f.current.e.readiness=R::Waiting; f.current.e.now+=100; f.status(10,2,1); f.hid.poll(); CHECK(!f.step() && f.flow.state()==S::Pending && f.flash.writes==writes+1);
	f.current.e.readiness=R::Ready; CHECK(f.step() && !f.step() && f.flash.writes==writes+2); // 新しい証拠を取得するまで待機した同一予約を進める。
	f.current.advancing=true; for(unsigned i=0;i<4;++i){ f.status(10,2,1); CHECK(f.step() && !f.step()); }
	CHECK(f.flow.state()==S::Saved && f.flash.writes==writes+6); f.status(10,2,2); f.restore(9); CHECK(f.request(9,1)[3]==2); f.edit(0);
}
void testCancel(){
	for(unsigned i=0;i<4;++i){ Fixture f; f.session(); f.status(9,1,1); f.approve(); f.status(10,1,1); const auto writes=f.flash.writes;
		if(i==0){ f.current.e.context.eligible=false; CHECK(!f.step()); }
		if(i==1){ f.current.e.readiness=R::Cancel; CHECK(!f.step()); }
		if(i==2){ CHECK(f.hid.executeChecked(true,[&](std::uint32_t){ f.events.observe(true,false); return true; })); }
		if(i==3){ CHECK(f.map.set(4,43,key(12))); CHECK(!f.step()); }
		CHECK(f.flow.state()!=S::Pending && f.flash.writes==writes); f.restore(4);
	}
}
void testUncertain(){
	Fixture f; f.session(); f.status(9,1,1); f.approve(); f.flash.failCommit=true;
	for(unsigned i=0;i<7;++i){ f.status(10,1,1); CHECK(f.step()); }
	CHECK(f.flow.state()==S::CommitUncertain); f.status(10,1,10); f.edit(4);
	f.hid.reset(); ++f.current.e.context.usb; f.events.observe(false,true); CHECK(!f.hid.beginSession()); f.status(9,1,10); CHECK(!f.step()); f.edit(4); f.restore(9);
}
void testTransaction(){
	Fixture f; f.session(); ConfigPacket p{}; p[0]=1; p[1]=5; imageWrite32(p.data()+4,7); imageWrite32(p.data()+8,KeymapTransaction<Actions>::imageSize()); CHECK(!f.exchange(p)[3] && f.tx.active()); CHECK(f.request(9,1)[3]==5 && f.tx.active()); p={}; p[0]=1; p[1]=8; CHECK(!f.exchange(p)[3] && !f.tx.active()); f.status(9,1,1); CHECK(f.flow.waiting());
}
// 実Masterで使うApprovalFeatureと同じ予約・USB証拠・最終ガードを検証する。
struct BoardFixture : Fixture {
	TransactionFeature<Actions> normal{config,tx};
	ApprovalFeature<decltype(normal),decltype(flow),UsbSaveEvents> board{normal,flow,events,7};
	void session(){ CHECK(flow.beginSession(current.e)); gesture(); repeat(0,3); CHECK(flow.mayEdit(current.e)); }
	ConfigPacket command(unsigned op,unsigned token=0){ ConfigPacket p{}; p[0]=1; p[1]=static_cast<std::uint8_t>(op); if(op==9 || op==10){ imageWrite32(p.data()+4,7); imageWrite32(p.data()+8,token); } return p; }
	bool send(const ConfigPacket& p){
		events.observe(true,false); auto& e=current.e; e.transactionActive=tx.active(); const bool allowed=flow.mayEdit(e); const bool saveAllowed=flow.sessionAllowed(e);
		return board.set(p.data(),p.size(),e,allowed,e.readiness==R::Ready,saveAllowed,e.context.eligible);
	}
	ConfigPacket receive(bool finish=true,bool readAllowed=true){
		const auto stamp=events.observe(true,false); events.setup(stamp,{0xa1,1,0x0300,3,16}); ConfigPacket r{};
		flow.sessionAllowed(current.e); CHECK(board.get(3,r.data(),r.size(),current.e.context.usb,readAllowed)==16); events.transfer(stamp,0x80,true,16); if(finish){ events.transfer(stamp,0,true,0); } return r;
	}
	ConfigPacket exchange(unsigned op,unsigned token=0,bool finish=true){ CHECK(send(command(op,token))); return receive(finish); }
	void status(unsigned op,unsigned token,unsigned wire,bool finish=true){ const auto r=exchange(op,token,finish); CHECK(!r[3] && imageRead32(r.data()+4)==7 && imageRead32(r.data()+8)==token && r[12]==wire); }
	bool step(bool revoke=false){
		auto& e=current.e; flow.sessionAllowed(e); if(!flow.readyToSave() || e.readiness!=R::Ready){ return false; }
		const auto token=board.pendingReceipt(e.context.usb); if(!board.take(e.context.usb,token,true)){ return false; }
		if(revoke){ events.observe(true,false); }
		flow.step([&](){ auto proof=current(); if(!events.permitted(7,token) || board.pendingReceipt(proof.context.usb)!=token){ proof.readiness=R::Cancel; } return proof; }); events.revoke(); return true;
	}
};
void testBoardSave(){
	BoardFixture f; const auto writes=f.flash.writes;
	f.session(); f.status(9,1,1); CHECK(f.flow.waiting() && !f.step()); // 最初のHID要求が承認を取り消さないこと。
	f.approve(); f.status(10,1,1,false); CHECK(!f.step()); f.status(10,1,1); CHECK(f.step() && !f.step());
	f.status(10,1,1); CHECK(f.step() && f.flash.writes==writes+1); f.restore(4);
	f.current.e.readiness=R::Waiting; f.current.e.now+=100; f.status(10,1,1); CHECK(!f.step() && f.flow.state()==S::Pending);
	f.current.e.readiness=R::Ready; CHECK(f.step()); for(unsigned i=0;i<4;++i){ f.status(10,1,1); CHECK(f.step()); }
	f.status(10,1,2); f.restore(9); CHECK(f.flash.writes==writes+6);
	f.board.reset(); f.status(10,1,2); CHECK(!f.step()); // 確定結果は同じ接続のリセットで失わないこと。
	CHECK(f.exchange(9,0)[3]==2);
}
void testBoardCancel(){
	for(unsigned i=0;i<4;++i){ BoardFixture f; f.session(); f.status(9,1,1); f.approve(); f.status(10,1,1); const auto writes=f.flash.writes;
		if(i==0){ CHECK(f.exchange(18)[3]==0 && f.board.takeLock() && !f.board.takeLock()); }
		if(i==1){ CHECK(f.step(true)); }
		if(i==2){ f.board.reset(); }
		if(i==3){ f.current.e.context.eligible=false; CHECK(!f.step()); }
		CHECK(!f.step() && f.flash.writes==writes); f.restore(4); unsigned expected=4; if(i==1){ expected=5; } f.status(10,1,expected);
	}
	BoardFixture f; f.session(); f.status(9,1,1); f.approve(); f.status(10,1,1); ++f.current.e.context.usb; f.events.observe(false,true); CHECK(!f.step()); CHECK(f.exchange(10,1)[3]==8); f.restore(4); f.session(); f.status(9,1,1);
}
void testBoardReadAndStatus(){
	BoardFixture f; f.session(); auto p=f.command(2); write16(p.data()+4,43); p[6]=4; CHECK(f.send(p)); const auto r=f.receive(true,false); CHECK(r[3]==4); for(std::size_t i=4;i<r.size();++i){ CHECK(!r[i]); }
	f.status(9,1,1); f.approve(); CHECK(f.send(f.command(10,1))); f.flow.cancel(f.current.e); CHECK(f.receive()[12]==4 && !f.step());
	BoardFixture u; u.session(); u.status(9,1,1); u.approve(); u.flash.failCommit=true; for(unsigned i=0;i<7;++i){ u.status(10,1,1); CHECK(u.step()); }
	u.status(10,1,10); u.board.reset(); ++u.current.e.context.usb; u.events.observe(false,true); u.status(9,1,10); CHECK(!u.step()); u.restore(9);
}
int main(){ testHid(); testCancel(); testUncertain(); testTransaction(); testBoardSave(); testBoardCancel(); testBoardReadAndStatus(); std::cout<<"approved save HID tests PASS\n"; }
