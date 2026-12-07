#include <history_compact_snapshot.hpp>
#include <storage_journal.hpp>
#include <history_compact_store.hpp>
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
	bool uncertain=false;
	Flash(){ for(auto& s:slots){ s.fill(0xff); } }
	bool read(unsigned s,std::size_t off,std::uint8_t* p,std::size_t n){ CHECK(s<2 && off<=20480 && n<=20480-off); std::copy_n(slots[s].begin()+off,n,p); return true; }
	bool eraseSector(unsigned s,std::size_t off){ CHECK(s<2 && off%4096==0 && off<=16384); std::fill_n(slots[s].begin()+off,4096,0xff); return true; }
	bool program(unsigned s,std::size_t off,const std::uint8_t* p,std::size_t n){ CHECK(s<2 && off%256==0 && n==256 && off<=20480-n); for(std::size_t i=0;i<n;++i){ CHECK((slots[s][off+i]&p[i])==p[i]); slots[s][off+i]&=p[i]; } return !(uncertain && off==20224); }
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
	auto noDowngrade=out; CHECK(!f.codec.downgradeInPlace(Board,Geometry,f.scratch,noDowngrade) && noDowngrade==out);
	v.limits={3,4}; CHECK(f.codec.encode(Board,Geometry,v,f.scratch,out));
	HistoryEditRequest duplicate{}; duplicate.kind=HistoryEditKind::DuplicateProfile; duplicate.id=1; duplicate.nameLength=1; duplicate.name[0]='X';
	Codec::Payload oversized{}; const auto untouched=oversized; CHECK(HistoryCompactEdit<Codec>::build(f.codec,out,Board,v.revision,Geometry,duplicate,f.scratch,oversized)==HistoryEditStatus::CapacityExceeded && oversized==untouched);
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
void testInPlaceMigration(){
	Fixture f;
	// レコードごとに異なるキーとDance長を与え、重なるコピーで後続画像を破壊しないことを検証する。
	std::array<DanceEntry,32> dance{}; for(std::size_t i=0;i<dance.size();++i){ dance[i].key=i; dance[i].binding.count=1; dance[i].binding.taps[0]=key(4+i); }
	std::array<std::uint8_t,1040> bytes{}; LegacyCodec::Legacy keys{};
	for(std::size_t i=0;i<f.old.count;++i){
		const std::size_t count=i%2?32:i; const auto size=danceImageSize(f.map,count);
		CHECK(f.map.set(0,0,key(4+i)) && saveKeymap(f.map,Board,keys.data(),keys.size()));
		CHECK(saveDanceImage(f.map,Board,dance.data(),count,bytes.data(),size) && f.legacy.pack(Board,keys,bytes.data(),size,f.old.entries[i].image));
	}
	CHECK(f.old.encode(f.original,Board,Geometry,f.legacy));
	Codec::View v{}; CHECK(f.codec.viewLegacy(Board,Geometry,f.original,f.scratch,v) && v.count==10 && v.revision==1);
	CHECK(f.codec.fromLegacy(Board,Geometry,f.old,f.scratch,f.packed)); imageWrite32(f.packed.data()+8,2);
	auto actual=f.original; CHECK(f.codec.migrateLegacyInPlace(Board,Geometry,f.scratch,actual) && actual==f.packed);
	CHECK(f.codec.decode(Board,Geometry,actual,f.scratch,v) && v.revision==2 && v.count==10);
	auto downgraded=actual; auto oldExpected=f.original; imageWrite32(oldExpected.data()+8,3);
	CHECK(f.codec.downgradeInPlace(Board,Geometry,f.scratch,downgraded) && downgraded==oldExpected);
	Legacy decoded{}; CHECK(decoded.decode(downgraded,Board,Geometry,f.legacy) && decoded.count==10 && decoded.revision==3);
	for(std::size_t i=0;i<decoded.count;++i){ CHECK(decoded.entries[i].image==f.old.entries[i].image && decoded.entries[i].name==f.old.entries[i].name); }
	for(auto pos:{3u,24u,28u,38u,72u,96u,992u,20191u}){ auto bad=actual; bad[pos]^=0xff; const auto before=bad; CHECK(!f.codec.downgradeInPlace(Board,Geometry,f.scratch,bad) && bad==before); }
	auto exhausted=actual; imageWrite32(exhausted.data()+8,UINT32_MAX); const auto exhaustedBefore=exhausted; CHECK(!f.codec.downgradeInPlace(Board,Geometry,f.scratch,exhausted) && exhausted==exhaustedBefore);
	for(auto pos:{3u,24u,28u,38u,72u,96u,112u,1008u,20191u}){ auto bad=f.original; bad[pos]^=0xff; const auto before=bad; CHECK(!f.codec.migrateLegacyInPlace(Board,Geometry,f.scratch,bad) && bad==before); }
	auto bad=f.original; imageWrite32(bad.data()+8,UINT32_MAX); const auto before=bad; CHECK(!f.codec.migrateLegacyInPlace(Board,Geometry,f.scratch,bad) && bad==before);
}
using Store=HistoryCompactStore<Codec,256,4096,Flash>;
using R=HistoryStoreResult;
void testStore(){
	Fixture f; Flash flash; Journal journal; auto yes=[](){return true;}; auto no=[](){return false;};
	Store store(flash,journal,f.codec,Board,Geometry); Codec::Payload current{},candidate{}; Codec::View view{};
	CHECK(store.load(current,f.scratch,view)==CompactHistorySource::Invalid);
	f.old.count=1; f.old.limits={3,3}; CHECK(f.old.encode(f.original,Board,Geometry,f.legacy));
	CHECK(journal.beginSave(flash,f.original)); while(journal.pending()){ journal.advanceSaveSectorizedPrepared<4096>(flash,yes); }
	const auto original=flash.slots;
	CHECK(store.load(current,f.scratch,view)==CompactHistorySource::LegacyV1 && view.count==1 && view.revision==1);
	CHECK(store.beginMigration(current,f.scratch,1,false,yes)==R::Denied && flash.slots==original);
	CHECK(store.beginMigration(current,f.scratch,2,true,yes)==R::Conflict && flash.slots==original);
	unsigned calls=0; CHECK(store.beginMigration(current,f.scratch,1,true,[&](){ return ++calls==1; })==R::Denied && flash.slots==original);
	CHECK(store.beginMigration(current,f.scratch,1,true,yes)==R::Pending && flash.slots==original);
	CHECK(store.load(candidate,f.scratch,view)==CompactHistorySource::Invalid && !view.count);
	CHECK(store.advance(no)==R::Aborted && flash.slots==original);
	CHECK(store.beginMigration(current,f.scratch,1,true,yes)==R::Pending);
	while(store.pending()){ store.advance(yes); } CHECK(store.state()==R::Saved);
	CHECK(store.load(current,f.scratch,view)==CompactHistorySource::CompactV2 && view.revision==2 && view.count==1);
	CHECK(store.beginMigration(current,f.scratch,2,true,yes)==R::Conflict);
	Codec::Entry next{}; LegacyCodec::View v{}; CHECK(f.legacy.view(Board,f.image.data(),f.image.size(),v)); next.keymap=v.keymap; next.dance=v.dance; next.danceSize=v.danceSize;
	CHECK(store.beginActiveSave(current,candidate,f.scratch,next,2,yes)==R::Unchanged);
	std::array<std::uint8_t,InputExtensionsImage::MaxBytes> ext{}; InputExtensionsConfig c; c.triggerCount=1; c.triggers[0]={30,2,0,1000};
	const auto n=InputExtensionsImage::size(c); CHECK(InputExtensionsImage::encode(Board,44,5,(1ull<<18)|(1ull<<20)|(1ull<<21),c,ext.data(),n)); next.extensions=ext.data(); next.extensionsSize=n;
	const auto migrated=flash.slots;
	CHECK(store.beginActiveSave(current,candidate,f.scratch,next,1,yes)==R::Conflict && flash.slots==migrated);
	CHECK(store.beginActiveSave(current,current,f.scratch,next,2,yes)==R::Invalid);
	CHECK(store.beginActiveSave(current,candidate,f.scratch,next,2,no)==R::Denied);
	CHECK(store.beginActiveSave(current,candidate,f.scratch,next,2,yes)==R::Pending && flash.slots==migrated);
	while(store.pending()){ store.advance(yes); } CHECK(store.state()==R::Saved);
	CHECK(store.load(current,f.scratch,view)==CompactHistorySource::CompactV2 && view.revision==3 && view.count==2 && view.entries[0].extensionsSize==n && !view.entries[1].extensionsSize && view.entries[1].info.id==3 && !view.entries[1].info.active);
	CHECK(std::equal(ext.begin(),ext.begin()+n,view.entries[0].extensions));
	const auto beforeDowngrade=flash.slots; CHECK(store.beginDowngrade(current,f.scratch,3,true,yes)==R::Conflict && flash.slots==beforeDowngrade);
	// 最終マーカー書込み後に失敗を返した場合、結果不明として同じ実行中の再保存と読取りを禁止する。
	next.extensions=nullptr; next.extensionsSize=0; flash.uncertain=true;
	CHECK(store.beginActiveSave(current,candidate,f.scratch,next,3,yes)==R::Pending);
	while(store.pending()){ store.advance(yes); } CHECK(store.state()==R::CommitUncertain);
	CHECK(store.beginActiveSave(current,candidate,f.scratch,next,3,yes)==R::Conflict && store.load(current,f.scratch,view)==CompactHistorySource::Invalid);
	Store sameJournal(flash,journal,f.codec,Board,Geometry); CHECK(sameJournal.load(current,f.scratch,view)==CompactHistorySource::Invalid);
	Journal reboot; Store recovered(flash,reboot,f.codec,Board,Geometry); CHECK(recovered.load(current,f.scratch,view)==CompactHistorySource::CompactV2 && view.revision==4 && view.count==3);
	// 最新の外側CRCが正しくても内側の版が不正なら古い有効画像を採用しない。
	flash.uncertain=false; current[3]=99; CHECK(reboot.beginSave(flash,current)); while(reboot.pending()){ reboot.advanceSaveSectorizedPrepared<4096>(flash,yes); }
	CHECK(recovered.load(current,f.scratch,view)==CompactHistorySource::Invalid && !view.count);
}
void testCompactEdit(){
	Fixture f; auto v=f.view; v.count=4; v.limits={3,3}; v.entries[1].info.kind=HistoryEntryKind::History;
	std::array<std::uint8_t,InputExtensionsImage::MaxBytes> ext{}; InputExtensionsConfig c; c.triggerCount=1; c.triggers[0]={30,2,0,1000};
	const auto n=InputExtensionsImage::size(c); CHECK(InputExtensionsImage::encode(Board,44,5,(1ull<<18)|(1ull<<20)|(1ull<<21),c,ext.data(),n)); v.entries[1].extensions=ext.data(); v.entries[1].extensionsSize=n;
	Codec::Payload current{},candidate{}; CHECK(f.codec.encode(Board,Geometry,v,f.scratch,current));
	using Edit=HistoryCompactEdit<Codec>; using S=HistoryEditStatus; using K=HistoryEditKind; using Z=HistorySnapshotResizeStatus;
	HistoryEditRequest r{}; r.kind=K::Rename; r.id=2; r.nameLength=1; r.name[0]='X';
	auto edit=[&](std::uint32_t rev){ return Edit::build(f.codec,current,Board,rev,Geometry,r,f.scratch,candidate); };
	auto accept=[&](){ current=candidate; CHECK(f.codec.decode(Board,Geometry,current,f.scratch,v)); };
	const auto before=candidate; CHECK(edit(2)==S::Conflict && candidate==before); CHECK(edit(1)==S::Ready); accept(); CHECK(v.revision==2 && v.entries[1].name[0]=='X' && v.entries[1].extensionsSize==n);
	r={}; r.kind=K::SetProtection; r.id=2; r.protection=true; CHECK(edit(2)==S::Ready); accept();
	r={}; r.kind=K::Remove; r.id=2; CHECK(edit(3)==S::Protected && candidate==current); r.id=1; CHECK(edit(3)==S::Protected);
	r={}; r.kind=K::DuplicateProfile; r.id=2; r.nameLength=1; r.name[0]='Y'; CHECK(edit(3)==S::Ready); accept(); CHECK(v.count==5 && v.entries[4].info.id==5 && v.entries[4].extensionsSize==n && !v.entries[4].info.protectedEntry);
	r={}; r.kind=K::SelectProfile; r.id=5; CHECK(edit(4)==S::Ready); accept(); CHECK(v.entries[4].info.active && !v.entries[0].info.active);
	r={}; r.kind=K::RestoreHistory; r.id=4; CHECK(edit(5)==S::Ready); accept(); CHECK(v.revision==6 && v.count==6 && !v.entries[4].extensionsSize && v.entries[5].extensionsSize==n && v.entries[5].info.id==6);
	CHECK(std::equal(ext.begin(),ext.begin()+n,v.entries[5].extensions));
	r={}; r.kind=K::RestoreHistory; r.id=6; CHECK(edit(6)==S::SelectionRequired && candidate==current); r.evict=2; CHECK(edit(6)==S::Protected); r.evict=4; CHECK(edit(6)==S::Ready); accept(); CHECK(v.revision==7 && v.count==6);
	std::uint32_t selected=2; std::size_t used=0;
	auto resize=[&](const std::uint32_t* ids,std::size_t count){ return Edit::resize(f.codec,current,Board,7,Geometry,{2,3},ids,count,f.scratch,candidate,used); };
	CHECK(resize(nullptr,0)==Z::SelectionRequired && !used && candidate==current); CHECK(resize(&selected,1)==Z::Protected); selected=6; CHECK(resize(&selected,1)==Z::Ready && used>0); accept(); CHECK(v.count==5 && v.revision==8 && v.limits.history==2 && v.usedBytes==used);
	// 物理操作の前に承認と改訂を再照合し、保存時も全画像を維持する。
	Flash flash; Journal journal; auto yes=[](){return true;}; CHECK(journal.beginSave(flash,current)); while(journal.pending()){ journal.advanceSaveSectorizedPrepared<4096>(flash,yes); }
	Store store(flash,journal,f.codec,Board,Geometry); const auto committed=flash.slots;
	r={}; r.kind=K::Rename; r.id=5; r.nameLength=1; r.name[0]='Z';
	CHECK(store.beginEdit(current,candidate,f.scratch,r,8,false,yes)==HistoryStoreResult::Denied && flash.slots==committed);
	CHECK(store.beginEdit(current,candidate,f.scratch,r,7,true,yes)==HistoryStoreResult::Conflict && flash.slots==committed);
	CHECK(store.beginEdit(current,candidate,f.scratch,r,8,true,yes)==HistoryStoreResult::Pending && flash.slots==committed);
	while(store.pending()){ store.advance(yes); } CHECK(store.state()==HistoryStoreResult::Saved);
	CHECK(store.load(current,f.scratch,v)==CompactHistorySource::CompactV2 && v.revision==9 && v.count==5);
	bool found=false; for(std::size_t i=0;i<v.count;++i){ if(v.entries[i].info.id==5){ found=true; CHECK(v.entries[i].name[0]=='Z' && v.entries[i].extensionsSize==n); } } CHECK(found);
	CHECK(store.beginResize(current,candidate,f.scratch,{2,4},nullptr,0,9,true,yes)==HistoryStoreResult::Pending);
	while(store.pending()){ store.advance(yes); } CHECK(store.state()==HistoryStoreResult::Saved);
	CHECK(store.load(current,f.scratch,v)==CompactHistorySource::CompactV2 && v.revision==10 && v.limits.profiles==4);
}
int main(){ testMigrationAndCapacity(); testJournal(); testInPlaceMigration(); testStore(); testCompactEdit(); std::cout<<"compact history PASS\n"; }
