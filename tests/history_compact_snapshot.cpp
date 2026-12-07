#include <history_compact_snapshot.hpp>
#include <storage_journal.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
constexpr std::uint32_t Board=0x53533434;
using LegacyCodec=HistoryConfigurationImage<896,32>;
using Legacy=HistorySnapshot<LegacyCodec::ImageBytes,10>;
using Codec=HistoryCompactSnapshot<896,32,10>;
using Journal=StorageJournal<std::tuple_size<Codec::Payload>::value,256>;
constexpr HistoryCapacityGeometry Geometry{LegacyCodec::ImageBytes,64,32,256,4096,40960};
static_assert(Journal::slotBytes()==20480,"retain both 20KiB banks");
struct Flash {
	std::array<std::array<std::uint8_t,20480>,2> slots{};
	Flash(){ for(auto& s:slots){ s.fill(0xff); } }
	bool read(unsigned s,std::size_t off,std::uint8_t* p,std::size_t n){ CHECK(s<2 && off<=20480 && n<=20480-off); std::copy_n(slots[s].begin()+off,n,p); return true; }
	bool eraseSector(unsigned s,std::size_t off){ CHECK(s<2 && off%4096==0 && off<=16384); std::fill_n(slots[s].begin()+off,4096,0xff); return true; }
	bool program(unsigned s,std::size_t off,const std::uint8_t* p,std::size_t n){ CHECK(s<2 && off%256==0 && n==256 && off<=20480-n); for(std::size_t i=0;i<n;++i){ CHECK((slots[s][off+i]&p[i])==p[i]); slots[s][off+i]&=p[i]; } return true; }
};
struct Fixture {
	std::array<Action,220> actions{};
	DynamicKeymap map{actions.data(),44,5}; LegacyCodec legacy{map}; Codec codec{map,(1ull<<18)|(1ull<<20)|(1ull<<21)};
	Legacy::Image image{}; Legacy::Payload original{},packed{}; Legacy old{}; Codec::View view{}; InputExtensionsConfig scratch{};
	Fixture(){
		LegacyCodec::Legacy keys{}; CHECK(saveKeymap(map,Board,keys.data(),keys.size()) && legacy.fromLegacy(Board,keys,image));
		CHECK(old.importLegacy(image,Board,{7,3},Geometry,legacy));
		for(std::size_t i=1;i<10;++i){ auto& e=old.entries[i]; e=old.entries[0]; e.info.id=i+1; e.info.active=false; e.info.kind=i<3?HistoryEntryKind::Profile:HistoryEntryKind::History; e.info.protectedEntry=i==2; e.info.recoveryRequired=i==9; e.nameLength=1; e.name[0]='A'+i; }
		old.count=10; CHECK(old.encode(original,Board,Geometry,legacy)); CHECK(codec.fromLegacy(Board,Geometry,old,scratch,packed)); CHECK(codec.decode(Board,Geometry,packed,scratch,view));
	}
};
void testMigrationAndCapacity(){
	Fixture f; auto& v=f.view;
	CHECK(v.count==10 && v.limits.history==7 && v.limits.profiles==3 && v.usedBytes==32+10*(64+896+16));
	for(std::size_t i=0;i<v.count;++i){ const auto& a=f.old.entries[i]; const auto& e=v.entries[i]; CHECK(e.info.id==a.info.id && e.info.active==a.info.active && e.info.protectedEntry==a.info.protectedEntry && e.info.recoveryRequired==a.info.recoveryRequired && e.name==a.name && e.nameLength==a.nameLength && !e.extensions && !e.extensionsSize); }
	const auto before=f.packed; CHECK(!f.codec.encode(Board,Geometry,v,f.scratch,f.packed) && f.packed==before);
	Legacy reject{}; CHECK(!reject.decode(f.packed,Board,Geometry,f.legacy));
	// 32 Dance割当と各拡張の最大件数を6枠に保持する。7枠では既存Payloadを超えることを検出する。
	std::array<DanceEntry,32> entries{}; for(std::size_t i=0;i<entries.size();++i){ entries[i].key=i; entries[i].binding.count=1; entries[i].binding.taps[0]=key(4); }
	std::array<std::uint8_t,1040> dance{}; CHECK(saveDanceImage(f.map,Board,entries.data(),entries.size(),dance.data(),dance.size()));
	InputExtensionsConfig c; const std::uint64_t reserved=(1ull<<18)|(1ull<<20)|(1ull<<21);
	c.comboCount=16;
	// 同じレイヤーの組合せはキーを共有できないため、独立した2キーを割り当てる。
	for(std::size_t i=0;i<16;++i){ const auto k=2*(i%4); c.combos[i]={(3ull<<k),1u<<(i/4),key(4)}; }
	c.stepCount=64; c.macroKey=43; for(std::size_t i=0;i<64;i+=2){ c.steps[i]={MacroOp::Press,4}; c.steps[i+1]={MacroOp::Release,4}; }
	c.triggerCount=8; for(std::size_t i=0;i<8;++i){ c.triggers[i]={22+i,1,4,60000}; }
	c.overrideCount=32; for(std::size_t i=0;i<32;++i){ c.overrides[i]={4,1,0,1,5,0,1u<<(i%5)}; }
	std::array<std::uint8_t,InputExtensionsImage::MaxBytes> ext{}; CHECK(InputExtensionsImage::encode(Board,44,5,reserved,c,ext.data(),ext.size()));
	for(std::size_t i=0;i<10;++i){ v.entries[i].dance=dance.data(); v.entries[i].danceSize=dance.size(); v.entries[i].extensions=ext.data(); v.entries[i].extensionsSize=ext.size(); }
	v.count=6; v.limits={3,3}; Codec::Payload out{}; const auto n=f.codec.measure(Board,Geometry,v,f.scratch);
	CHECK(n==32+6*(64+896+1040+1112) && n<=out.size()); CHECK(f.codec.encode(Board,Geometry,v,f.scratch,out));
	Codec::View loaded; CHECK(f.codec.decode(Board,Geometry,out,f.scratch,loaded) && loaded.usedBytes==n && loaded.entries[5].extensionsSize==ext.size());
	v.count=7; v.limits={4,3}; const auto saved=out; CHECK(f.codec.measure(Board,Geometry,v,f.scratch)>out.size()); CHECK(!f.codec.encode(Board,Geometry,v,f.scratch,out) && saved==out);
	for(auto at:{0u,3u,20u,24u,28u,36u,38u,72u,76u,80u,96u,992u,2032u}){ auto bad=saved; bad[at]^=0xff; CHECK(!f.codec.decode(Board,Geometry,bad,f.scratch,loaded) && !loaded.count); }
	auto bad=saved; bad.back()=1; CHECK(!f.codec.decode(Board,Geometry,bad,f.scratch,loaded));
}
void testJournal(){
	Fixture f; Flash initial; Journal first; auto yes=[](){return true;};
	CHECK(first.beginSave(initial,f.original)); while(first.pending()){ first.advanceSaveSectorizedPrepared<4096>(initial,yes); } CHECK(first.saveState()==JournalSaveStep::Saved);
	for(unsigned cut=0;cut<=105;++cut){
		auto flash=initial; Journal writer; CHECK(writer.beginSave(flash,f.packed)); for(unsigned i=0;i<cut && writer.pending();++i){ writer.advanceSaveSectorizedPrepared<4096>(flash,yes); }
		CHECK(writer.saveState()==(cut==105?JournalSaveStep::Saved:JournalSaveStep::Pending));
		Journal reboot; Codec::Payload actual{}; CHECK(reboot.load(flash,actual)); CHECK(actual==(writer.saveState()==JournalSaveStep::Saved?f.packed:f.original));
		if(writer.saveState()==JournalSaveStep::Saved){ Codec::View view{}; CHECK(f.codec.decode(Board,Geometry,actual,f.scratch,view) && view.count==10); }
	}
}
int main(){ testMigrationAndCapacity(); testJournal(); std::cout<<"compact history PASS\n"; }
