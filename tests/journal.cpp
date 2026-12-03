#include <storage_journal.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using Journal=StorageJournal<48,16>;
struct Flash {
	std::array<std::array<std::uint8_t,Journal::slotBytes()>,2> slots;
	std::size_t budget=100000;
	bool readable=true;
	Flash(){ for(auto& s:slots){ s.fill(0xff); } }
	bool read(unsigned s,std::size_t off,std::uint8_t* p,std::size_t n){ if(!readable || s>=2 || off>slots[s].size() || n>slots[s].size()-off){ return false; } std::copy_n(slots[s].begin()+off,n,p); return true; }
	bool erase(unsigned s){ for(auto& v:slots[s]){ if(!budget){ return false; } --budget; v=0xff; } return true; }
	bool program(unsigned s,std::size_t off,const std::uint8_t* p,std::size_t n){ CHECK(off%16==0 && n==16); for(std::size_t i=0;i<n;++i){ if(!budget){ return false; } --budget; CHECK((slots[s][off+i]&p[i])==p[i]); slots[s][off+i]&=p[i]; } return true; }
};
void testJournal(){
	Journal j; Flash f; Journal::Payload a{},b{},c{},out{}; a.fill(1); b.fill(2); c.fill(3);
	CHECK(!j.load(f,out)); CHECK(j.save(f,a)); CHECK(j.load(f,out) && out==a); CHECK(j.save(f,b)); CHECK(j.load(f,out) && out==b);
	// 次回保存中の全バイト境界で電源断を模擬する。
	for(std::size_t n=0;n<=2*Journal::slotBytes();++n){ auto interrupted=f; interrupted.budget=n; const bool ok=j.save(interrupted,c); CHECK(j.load(interrupted,out)); CHECK(out==b || out==c); if(ok){ CHECK(out==c); } }
	auto bad=f; bad.slots[1][8]^=1; CHECK(j.load(bad,out) && out==a);
	bad=f; bad.readable=false; const auto before=bad.slots; CHECK(!j.save(bad,c) && bad.slots==before);
	// 世代番号の周回を検査する。
	imageWrite32(f.slots[0].data()+4,0xfffffffeu); imageWrite32(f.slots[0].data()+56,keymapCrc(f.slots[0].data(),56));
	imageWrite32(f.slots[1].data()+4,0xffffffffu); imageWrite32(f.slots[1].data()+56,keymapCrc(f.slots[1].data(),56));
	CHECK(j.save(f,c)); CHECK(j.load(f,out) && out==c);
}
void testStaged(){
	Journal j; Flash baseline; Journal::Payload a{},b{},out{}; a.fill(1); b.fill(2);
	CHECK(j.save(baseline,a));
	// 消去・4ページの本体・コミットの各境界で許可を失効させる。
	for(unsigned n=0;n<6;++n){
		auto f=baseline; const auto initial=f.budget; CHECK(j.beginSave(f,b)); CHECK(f.budget==initial);
		CHECK(!j.beginSave(f,a) && !j.load(f,out) && !j.save(f,a));
		for(unsigned i=0;i<n;++i){ const auto before=f.budget; CHECK(j.advanceSave(f,[](){ return true; })==JournalSaveStep::Pending); CHECK(before-f.budget==(i==0?Journal::slotBytes():16)); }
		const auto before=f.slots; CHECK(j.advanceSave(f,[](){ return false; })==JournalSaveStep::Aborted); CHECK(f.slots==before);
		CHECK(j.advanceSave(f,[](){ return true; })==JournalSaveStep::Aborted && f.slots==before);
		CHECK(j.load(f,out) && out==a);
	}
	auto f=baseline; CHECK(j.beginSave(f,b)); for(unsigned i=0;i<5;++i){ CHECK(j.advanceSave(f,[](){ return true; })==JournalSaveStep::Pending); }
	unsigned calls=0; CHECK(j.advanceSave(f,[&](){ return ++calls==1; })==JournalSaveStep::Aborted); CHECK(calls==2 && j.load(f,out) && out==a);
	f=baseline; CHECK(j.beginSave(f,b)); for(unsigned i=0;i<5;++i){ CHECK(j.advanceSave(f,[](){ return true; })==JournalSaveStep::Pending); }
	f.slots[1][8]^=1; CHECK(j.advanceSave(f,[](){ return true; })==JournalSaveStep::Failed); CHECK(j.load(f,out) && out==a);
	f=baseline; CHECK(j.beginSave(f,b)); for(unsigned i=0;i<5;++i){ CHECK(j.advanceSave(f,[](){ return true; })==JournalSaveStep::Pending); }
	f.budget=4; CHECK(j.advanceSave(f,[](){ return true; })==JournalSaveStep::CommitUncertain); CHECK(j.load(f,out) && out==b);
	f=baseline; CHECK(j.beginSave(f,b)); CHECK(j.advanceSave(f,[](){ return true; })==JournalSaveStep::Pending); j.abortSave(); CHECK(j.saveState()==JournalSaveStep::Aborted && j.load(f,out) && out==a);
	f=baseline; CHECK(j.beginSave(f,b)); for(unsigned i=0;i<5;++i){ CHECK(j.advanceSave(f,[](){ return true; })==JournalSaveStep::Pending); }
	CHECK(j.advanceSave(f,[](){ return true; })==JournalSaveStep::Saved && j.load(f,out) && out==b);
}
int main(){ testJournal(); testStaged(); std::cout<<"journal tests PASS\n"; }
