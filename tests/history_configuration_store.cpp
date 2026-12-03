#include <history_reserved_service.hpp>
#include <history_rp2040_layout.hpp>
#include <history_configuration_image.hpp>
#include <cstdlib>
#include <iostream>
#include <vector>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using Codec=HistoryConfigurationImage<896,32>;
using Snapshot=HistorySnapshot<Codec::ImageBytes,10>;
struct Port {
	Rp2040LayoutEvidence e{0x200000,0x10000000,0x100f3000,0x100f4000,0x10100000,0x10100000,0x10200000,0x10100000,0x10101000};
	std::vector<std::uint8_t> data=std::vector<std::uint8_t>(0x200000,0xff);
	bool active=false,busy=false,failLeave=false,boot=false;
	unsigned entries=0,leaves=0,operations=0,leaseOps=0;
	bool onCore0() const{ return true; }
	FlashEnter enter(){ CHECK(!active && !boot); if(busy){ return FlashEnter::Busy; } active=true; leaseOps=0; ++entries; return FlashEnter::Acquired; }
	bool leave(){ CHECK(active && leaseOps<=1); active=false; ++leaves; return !failLeave; }
	std::size_t capacity(){ return e.capacity; }
	bool layouts(FlashLayout& old,FlashLayout& next){ return (active || boot) && rp2040History48Layout(e,old,next); }
	bool read(std::size_t off,std::uint8_t* out,std::size_t n){ CHECK((active || boot) && off>=0xf4000 && off+n<=0x100000 && n<=4096-off%4096); std::copy_n(data.begin()+off,n,out); return true; }
	bool erase(std::size_t off,std::size_t n){ CHECK(active && ++leaseOps==1 && n==4096 && off>=0xf4000 && off+n<=0xfe000); ++operations; std::fill_n(data.begin()+off,n,0xff); return true; }
	bool program(std::size_t off,const std::uint8_t* in,std::size_t n){ CHECK(active && ++leaseOps==1 && n==256 && off>=0xf4000 && off+n<=0xfe000); ++operations; std::copy_n(in,n,data.begin()+off); return true; }
};
struct LegacyFlash {
	Port& p;
	bool read(unsigned s,std::size_t off,std::uint8_t* out,std::size_t n){ std::copy_n(p.data.begin()+0xfe000+s*4096+off,n,out); return true; }
	bool erase(unsigned s){ std::fill_n(p.data.begin()+0xfe000+s*4096,4096,0xff); return true; }
	bool program(unsigned s,std::size_t off,const std::uint8_t* in,std::size_t n){ std::copy_n(in,n,p.data.begin()+0xfe000+s*4096+off); return true; }
};
using Service=HistoryReservedService<Snapshot,256,4096,Port,896>;
using R=HistoryStoreResult;
const HistoryCapacityGeometry g{Codec::ImageBytes,64,32,256,4096,40960};
// 旧ジャーナルと異なる長さの新画像を全物理操作境界で検査する。
void testMigration(){
	std::array<Action,220> actions{}; DynamicKeymap map(actions.data(),44,5); Codec codec(map);
	Codec::Legacy legacy{}; Codec::Image expected{}; CHECK(saveKeymap(map,42,legacy.data(),legacy.size()) && codec.fromLegacy(42,legacy,expected));
	auto yes=[](){ return true; }; auto no=[](){ return false; };
	auto convert=[&](std::uint32_t board,const Codec::Legacy& old,Codec::Image& out){ return codec.fromLegacy(board,old,out); };
	Port initial; LegacyFlash old{initial}; StorageJournal<896,256> journal; CHECK(journal.save(old,legacy));
	const auto original=initial.data;
	constexpr unsigned steps=85;
	static_assert(StorageJournal<std::tuple_size<Snapshot::Payload>::value,256>::slotBytes()==20480,"20KiB journal required");
	for(unsigned cut=0;cut<=steps;++cut){
		Port p; p.data=original; Service service(p,g); Snapshot scratch; Service::LegacyImage readBuffer{};
		CHECK(service.beginMigrationConverted(scratch,readBuffer,42,{3,3},codec,convert,no)==R::Denied && p.operations==0);
		CHECK(service.beginMigrationConverted(scratch,readBuffer,42,{3,3},codec,convert,yes)==R::Pending && p.operations==0);
		for(unsigned i=0;i<cut;++i){ CHECK(service.advance(yes)==(i+1==steps?R::Saved:R::Pending)); }
		CHECK(p.operations==cut && p.entries==p.leaves && !p.active);
		Service reboot(p,g); p.boot=true;
		CHECK(reboot.bootLoad(scratch,42,codec)==(cut==steps)); p.boot=false;
		if(cut==steps){
			CHECK(scratch.revision==1 && scratch.count==1 && scratch.entries[0].image==expected);
			CHECK(reboot.beginMigrationConverted(scratch,readBuffer,42,{3,3},codec,convert,yes)==R::Conflict);
		}else{
			CHECK(reboot.beginMigrationConverted(scratch,readBuffer,42,{3,3},codec,convert,yes)==R::Pending); reboot.cancel();
		}
		CHECK(std::equal(p.data.begin(),p.data.begin()+0xf4000,original.begin()) && std::equal(p.data.begin()+0xfe000,p.data.end(),original.begin()+0xfe000));
	}
	std::cout<<"service RAM objects: "<<sizeof(Service)+sizeof(Snapshot)+2*sizeof(Snapshot::Payload)+sizeof(Service::View)+sizeof(Service::LegacyImage)<<" bytes\n";
}
// KCHIの個別編集・上限変更を外部の全画像バッファなしで検証する。
void testCompactEdit(){
	std::array<Action,220> actions{}; DynamicKeymap map(actions.data(),44,5); Codec codec(map);
	Codec::Legacy legacy{},readBuffer{}; Codec::Image active{}; CHECK(saveKeymap(map,42,legacy.data(),legacy.size()));
	DanceEntry dance{1,0,{{key(4),{},{}},key(5),1}}; std::array<std::uint8_t,48> danceImage{};
	CHECK(saveDanceImage(map,42,&dance,1,danceImage.data(),danceImage.size()) && codec.pack(42,legacy,danceImage.data(),danceImage.size(),active));
	Port initial; LegacyFlash old{initial}; StorageJournal<896,256> journal; CHECK(journal.save(old,legacy)); const auto original=initial.data;
	auto yes=[](){ return true; }; auto no=[](){ return false; };
	auto convert=[&](std::uint32_t board,const Codec::Legacy& image,Codec::Image& out){ return codec.fromLegacy(board,image,out); };
	Service init(initial,g); Snapshot scratch; Service::View view;
	CHECK(init.beginActiveSave(scratch,readBuffer,active,42,{3,3},HistoryBootSource::Legacy,1,codec,convert,yes)==R::Pending);
	constexpr unsigned steps=105;
	for(unsigned i=0;i<steps;++i){ const auto ops=initial.operations; CHECK(init.advance(yes)==(i+1==steps?R::Saved:R::Pending)); CHECK(initial.operations-ops<=1); }
	CHECK(initial.operations==85 && initial.entries==initial.leaves);
	const auto baseline=initial.data; const HistoryResizeContext context{77,1,2}; using E=HistoryEditStatus; using S=HistorySnapshotResizeStatus;
	HistoryEditRequest req; req.kind=HistoryEditKind::Rename; req.id=1; req.nameLength=1; req.name[0]='A';
	for(unsigned cut=0;cut<=steps;++cut){
		Port p; p.data=baseline; Service service(p,g); E status=E::Invalid; std::uint64_t id=0;
		CHECK(service.prepareEditCompact(scratch,42,context,req,status,id,codec,yes) && status==E::Ready && id && !p.operations);
		CHECK(service.listCommitted(scratch,42,context,view,codec,yes) && view.count==2 && !view.entries[0].nameLength);
		CHECK(service.confirmEditCompact(scratch,42,context,req,id,true,codec,yes)==R::Pending && !p.operations);
		CHECK(!service.listCommitted(scratch,42,context,view,codec,yes) && !view.count);
		for(unsigned i=0;i<cut;++i){ const auto ops=p.operations; CHECK(service.advance(yes)==(i+1==steps?R::Saved:R::Pending)); CHECK(p.operations-ops<=1); }
		CHECK(p.operations==(cut<=84?cut:(cut==steps?85:84)) && p.entries==p.leaves && !p.active);
		Service reboot(p,g); const auto revision=cut==steps?3u:2u;
		CHECK(reboot.listCommitted(scratch,42,{77,2,revision},view,codec,yes) && view.count==2 && view.revision==revision && view.entries[0].nameLength==(cut==steps?1:0));
		CHECK(scratch.entries[0].image==active && scratch.entries[0].info.active && scratch.entries[1].info.kind==HistoryEntryKind::History);
		if(cut==steps){ CHECK(view.entries[0].name[0]=='A'); }
		CHECK(std::equal(p.data.begin(),p.data.begin()+0xf4000,original.begin()) && std::equal(p.data.begin()+0xfe000,p.data.end(),original.begin()+0xfe000));
	}
	Port p; p.data=baseline; Service service(p,g); E status=E::Invalid; std::uint64_t id=0;
	auto prepare=[&](auto guard){ return service.prepareEditCompact(scratch,42,context,req,status,id,codec,guard); };
	auto confirm=[&](auto guard){ return service.confirmEditCompact(scratch,42,context,req,id,true,codec,guard); };
	CHECK(!prepare(no) && !id); unsigned checks=0; CHECK(!prepare([&](){ return ++checks<4; }) && !id);
	CHECK(prepare(yes) && confirm(no)==R::Denied && confirm(yes)==R::Conflict);
	CHECK(prepare(yes)); checks=0; CHECK(confirm([&](){ return ++checks==1; })==R::Denied && confirm(yes)==R::Conflict);
	CHECK(prepare(yes)); CHECK(service.prepareCompact(scratch,42,context,{2,2},nullptr,0,view,codec,yes) && view.status==S::AwaitingConfirmation && view.proposal!=id);
	CHECK(confirm(yes)==R::Conflict && !p.operations);
	CHECK(service.prepareCompact(scratch,42,context,{2,2},nullptr,0,view,codec,yes));
	CHECK(service.confirmCompact(scratch,42,context,{2,2},nullptr,0,view.proposal,true,codec,yes)==R::Pending && !p.operations);
	CHECK(service.advance(no)==R::Aborted && p.data==baseline);
	CHECK(service.prepareCompact(scratch,42,context,{2,2},nullptr,0,view,codec,yes));
	CHECK(service.confirmCompact(scratch,42,context,{2,2},nullptr,0,view.proposal,true,codec,yes)==R::Pending);
	for(unsigned i=0;i<steps-1;++i){ CHECK(service.advance(yes)==R::Pending); }
	p.failLeave=true; CHECK(service.advance(yes)==R::CommitUncertain && service.faulted());
	CHECK(!prepare(yes) && !service.listCommitted(scratch,42,{77,1,3},view,codec,yes) && !view.count);
	p.failLeave=false; Service reboot(p,g); CHECK(reboot.listCommitted(scratch,42,{77,2,3},view,codec,yes) && view.limits.history==2 && view.limits.profiles==2 && scratch.entries[0].image==active);
	std::cout<<"compact service RAM objects: "<<sizeof(Service)+sizeof(Snapshot)+sizeof(Service::View)+sizeof(Service::LegacyImage)<<" bytes\n";
}
int main(){ testMigration(); testCompactEdit(); std::cout<<"history configuration store tests PASS\n"; }
