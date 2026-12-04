#include <history_reserved_service.hpp>
#include <history_rp2040_layout.hpp>
#include <history_kckm_validator.hpp>
#include <cstdlib>
#include <iostream>
#include <vector>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using Snapshot=HistorySnapshot<896,8>;
struct Port {
	Rp2040LayoutEvidence e{0x200000,0x10000000,0x100f9000,0x100fa000,0x10100000,0x10100000,0x10200000,0x10100000,0x10101000};
	std::vector<std::uint8_t> data=std::vector<std::uint8_t>(0x200000,0xff);
	bool active=false,busy=false,failLeave=false,boot=false;
	unsigned entries=0,leaves=0,operations=0,leaseOps=0;
	bool onCore0() const{ return true; }
	FlashEnter enter(){ CHECK(!active && !boot); if(busy){ return FlashEnter::Busy; } active=true; leaseOps=0; ++entries; return FlashEnter::Acquired; }
	bool leave(){ CHECK(active && leaseOps<=1); active=false; ++leaves; return !failLeave; }
	std::size_t capacity(){ return e.capacity; }
	bool layouts(FlashLayout& old,FlashLayout& next){ return (active || boot) && rp2040HistoryLayout(e,old,next); }
	bool read(std::size_t off,std::uint8_t* out,std::size_t n){ CHECK((active || boot) && off>=0xfa000 && off+n<=0x100000 && n<=4096-off%4096); std::copy_n(data.begin()+off,n,out); return true; }
	bool erase(std::size_t off,std::size_t n){ CHECK(active && ++leaseOps==1 && n==4096 && off>=0xfa000 && off+n<=0xfe000); ++operations; std::fill_n(data.begin()+off,n,0xff); return true; }
	bool program(std::size_t off,const std::uint8_t* in,std::size_t n){ CHECK(active && ++leaseOps==1 && n==256 && off>=0xfa000 && off+n<=0xfe000); ++operations; std::copy_n(in,n,data.begin()+off); return true; }
};
struct LegacyFlash {
	Port& p;
	bool read(unsigned s,std::size_t off,std::uint8_t* out,std::size_t n){ std::copy_n(p.data.begin()+0xfe000+s*4096+off,n,out); return true; }
	bool erase(unsigned s){ std::fill_n(p.data.begin()+0xfe000+s*4096,4096,0xff); return true; }
	bool program(unsigned s,std::size_t off,const std::uint8_t* in,std::size_t n){ std::copy_n(in,n,p.data.begin()+0xfe000+s*4096+off); return true; }
};
using Service=HistoryReservedService<Snapshot,256,4096,Port>;
using R=HistoryStoreResult;
const HistoryCapacityGeometry g{896,64,32,256,4096,16384};
void testService(){
	Port p; LegacyFlash old{p}; StorageJournal<896,256> journal; std::array<Action,220> actions{}; DynamicKeymap map(actions.data(),44,5); HistoryKckmValidator validator(map); Snapshot::Image legacy{};
	CHECK(saveKeymap(map,42,legacy.data(),legacy.size()) && journal.save(old,legacy));
	const auto original=p.data; Service service(p,g); Snapshot scratch; Snapshot::Payload image{},candidate{}; Service::View view;
	auto yes=[](){ return true; }; auto no=[](){ return false; };
	CHECK(service.beginMigration(scratch,42,{3,3},validator,yes)==R::Pending && p.operations==0 && p.entries==p.leaves);
	CHECK(service.advance(yes)==R::Pending && p.operations==1); p.busy=true; CHECK(service.advance(yes)==R::StorageError && !service.pending()); p.busy=false;
	CHECK(service.beginMigration(scratch,42,{3,3},validator,yes)==R::Pending); while(service.pending()){ service.advance(yes); }
	CHECK(service.state()==R::Saved && p.entries==p.leaves && !p.active);
	p.boot=true; CHECK(service.bootLoad(scratch,42,validator) && scratch.entries[0].image==legacy); p.boot=false;
	const HistoryResizeContext context{77,1,1};
	CHECK(service.prepare(scratch,image,42,context,{4,3},nullptr,0,view,validator,yes) && view.proposal);
	CHECK(service.confirm(scratch,image,candidate,42,context,{4,3},nullptr,0,view.proposal,true,validator,no)==R::Denied);
	CHECK(service.prepare(scratch,image,42,context,{4,3},nullptr,0,view,validator,yes));
	CHECK(service.confirm(scratch,image,candidate,42,context,{4,3},nullptr,0,view.proposal,true,validator,yes)==R::Pending);
	for(unsigned i=0;i<33;++i){ CHECK(service.advance(yes)==R::Pending); }
	p.failLeave=true; CHECK(service.advance(yes)==R::CommitUncertain && service.faulted()); CHECK(service.beginMigration(scratch,42,{3,3},validator,yes)==R::Conflict);
	p.failLeave=false; Service reboot(p,g); p.boot=true; CHECK(reboot.bootLoad(scratch,42,validator) && scratch.revision==2); p.boot=false;
	CHECK(std::equal(p.data.begin(),p.data.begin()+0xfa000,original.begin()) && std::equal(p.data.begin()+0xfe000,p.data.end(),original.begin()+0xfe000));
	std::cout<<"service RAM objects: "<<sizeof(Service)+sizeof(Snapshot)+2*sizeof(Snapshot::Payload)+sizeof(Service::View)<<" bytes\n";
}
void testEdit(){
	Port p; LegacyFlash old{p}; StorageJournal<896,256> journal; std::array<Action,220> actions{}; DynamicKeymap map(actions.data(),44,5); HistoryKckmValidator validator(map); Snapshot::Image legacy{};
	CHECK(saveKeymap(map,42,legacy.data(),legacy.size()) && journal.save(old,legacy));
	const auto original=p.data; Service service(p,g); Snapshot scratch; Snapshot::Payload image{},candidate{}; Service::View view;
	auto yes=[](){ return true; }; auto no=[](){ return false; };
	const HistoryResizeContext context{77,1,1}; using E=HistoryEditStatus;
	CHECK(!service.listCommitted(scratch,42,context,view,validator,yes) && !view.count);
	CHECK(service.beginMigration(scratch,42,{3,3},validator,yes)==R::Pending); while(service.pending()){ service.advance(yes); }
	const auto baseline=p.data; const auto ops=p.operations;
	HistoryEditRequest req; req.kind=HistoryEditKind::Rename; req.id=1; req.nameLength=1; req.name[0]='A';
	E status=E::Invalid; std::uint64_t id=0;
	auto prepare=[&](auto guard){ return service.prepareEdit(scratch,image,42,context,req,status,id,validator,guard); };
	auto confirm=[&](auto guard,bool ok=true){ return service.confirmEdit(scratch,image,candidate,42,context,req,id,ok,validator,guard); };
	CHECK(!service.listCommitted(scratch,42,context,view,validator,no) && !view.count);
	CHECK(!service.listCommitted(scratch,42,{77,1,2},view,validator,yes) && !view.count);
	CHECK(service.listCommitted(scratch,42,context,view,validator,yes) && view.count==1 && !view.proposal && view.revision==1 && !view.entries[0].nameLength);
	CHECK(view.capacity.fixedBytes==16384 && view.capacity.deltaKnown && !view.capacity.minimumDeltaBytes);
	CHECK(!prepare(no) && !id && status==E::Invalid);
	unsigned checks=0; CHECK(!prepare([&](){ return ++checks<4; }) && !id && status==E::Invalid);
	CHECK(prepare(yes) && id && status==E::Ready);
	CHECK(service.listCommitted(scratch,42,context,view,validator,yes) && !view.entries[0].nameLength && !view.proposal);
	CHECK(confirm(no)==R::Denied && confirm(yes)==R::Conflict);
	CHECK(prepare(yes) && confirm(yes,false)==R::Conflict);
	CHECK(prepare(yes)); p.busy=true; CHECK(confirm(yes)==R::StorageError); p.busy=false; CHECK(confirm(yes)==R::Conflict);
	CHECK(prepare(yes)); CHECK(service.prepare(scratch,image,42,context,{4,3},nullptr,0,view,validator,yes) && view.proposal); CHECK(confirm(yes)==R::Conflict);
	CHECK(prepare(yes) && confirm(yes)==R::Pending && p.operations==ops);
	CHECK(!service.listCommitted(scratch,42,context,view,validator,yes) && !view.count);
	CHECK(service.advance(no)==R::Aborted && p.data==baseline);
	CHECK(prepare(yes) && confirm(yes)==R::Pending);
	for(unsigned i=0;i<33;++i){ CHECK(service.advance(yes)==R::Pending); }
	p.failLeave=true; CHECK(service.advance(yes)==R::CommitUncertain && service.faulted());
	CHECK(!service.listCommitted(scratch,42,context,view,validator,yes) && !view.count);
	CHECK(!prepare(yes) && !id && confirm(yes)==R::Conflict);
	p.failLeave=false; Service reboot(p,g);
	CHECK(reboot.listCommitted(scratch,42,{77,2,2},view,validator,yes) && view.entries[0].nameLength==1 && view.entries[0].name[0]=='A');
	CHECK(std::equal(p.data.begin(),p.data.begin()+0xfa000,original.begin()) && std::equal(p.data.begin()+0xfe000,p.data.end(),original.begin()+0xfe000));
	CHECK(p.entries==p.leaves && !p.active);
}
void testCommittedRead(){
	Port p; LegacyFlash old{p}; StorageJournal<896,256> journal; std::array<Action,220> actions{}; DynamicKeymap map(actions.data(),44,5); HistoryKckmValidator validator(map); Snapshot::Image legacy{};
	CHECK(saveKeymap(map,42,legacy.data(),legacy.size()) && journal.save(old,legacy));
	Service service(p,g); Snapshot scratch{},decoded{}; Snapshot::Payload out{},expected{};
	const HistoryResizeContext context{77,1,1};
	auto yes=[](){ return true; }; auto no=[](){ return false; };
	auto zero=[&](){ return std::all_of(out.begin(),out.end(),[](std::uint8_t b){ return !b; }); };
	CHECK(!service.readCommitted(scratch,out,42,context,validator,yes) && zero());
	CHECK(service.beginMigration(scratch,42,{3,3},validator,yes)==R::Pending);
	CHECK(!service.readCommitted(scratch,out,42,context,validator,yes) && zero());
	while(service.pending()){ service.advance(yes); }
	CHECK(service.state()==R::Saved);
	const auto operations=p.operations,leases=p.entries;
	out.fill(0x5a); CHECK(!service.readCommitted(scratch,out,42,context,validator,no) && zero() && p.entries==leases);
	CHECK(!service.readCommitted(scratch,out,42,{0,1,1},validator,yes) && zero());
	CHECK(!service.readCommitted(scratch,out,42,{77,1,2},validator,yes) && zero());
	CHECK(!service.readCommitted(scratch,out,43,context,validator,yes) && zero());
	for(unsigned limit:{2u,3u}){ unsigned calls=0; out.fill(0x5a); CHECK(!service.readCommitted(scratch,out,42,context,validator,[&](){ return ++calls<limit; }) && zero()); }
	CHECK(service.readCommitted(scratch,out,42,context,validator,yes) && decoded.decode(out,42,g,validator) && decoded.entries[0].image==legacy);
	expected=out; CHECK(map.set(0,0,key(9)));
	CHECK(service.readCommitted(scratch,out,42,context,validator,yes) && out==expected);
	p.failLeave=true; CHECK(!service.readCommitted(scratch,out,42,context,validator,yes) && zero() && service.faulted());
	p.failLeave=false; Service reboot(p,g);
	CHECK(reboot.readCommitted(scratch,out,42,{77,2,1},validator,yes) && out==expected);
	CHECK(p.operations==operations && p.entries==p.leaves && !p.active);
}
void testCommittedEntryRead(){
	Port p; LegacyFlash old{p}; StorageJournal<896,256> journal; std::array<Action,220> actions{}; DynamicKeymap map(actions.data(),44,5); HistoryKckmValidator validator(map); Snapshot::Image legacy{};
	CHECK(saveKeymap(map,42,legacy.data(),legacy.size()) && journal.save(old,legacy));
	Service service(p,g); Snapshot scratch{}; HistoryBackupEntry<Snapshot>::Bytes out{},expected{};
	const HistoryResizeContext context{77,1,1};
	auto yes=[](){ return true; }; auto no=[](){ return false; };
	auto zero=[&](){ return std::all_of(out.begin(),out.end(),[](std::uint8_t b){ return !b; }); };
	auto read=[&](std::uint32_t id,auto guard){ out.fill(0x5a); return service.readCommittedEntry(scratch,out,42,context,id,validator,guard); };
	CHECK(!read(1,yes) && zero());
	CHECK(service.beginMigration(scratch,42,{3,3},validator,yes)==R::Pending);
	CHECK(!read(1,yes) && zero());
	while(service.pending()){ service.advance(yes); }
	CHECK(service.state()==R::Saved);
	const auto operations=p.operations;
	CHECK(!read(0,yes) && zero()); CHECK(!read(2,yes) && zero()); CHECK(!read(1,no) && zero());
	for(unsigned limit:{2u,3u}){ unsigned calls=0; CHECK(!read(1,[&](){ return ++calls<limit; }) && zero()); }
	CHECK(!service.readCommittedEntry(scratch,out,42,{77,1,2},1,validator,yes) && zero());
	CHECK(read(1,yes)); Snapshot::Entry decoded{};
	CHECK(HistoryBackupEntry<Snapshot>::decode(out,42,decoded,validator) && decoded.info.id==1 && decoded.info.active && decoded.image==legacy);
	expected=out; CHECK(map.set(0,0,key(9))); CHECK(read(1,yes) && out==expected);
	p.failLeave=true; CHECK(!read(1,yes) && zero() && service.faulted()); p.failLeave=false;
	Service reboot(p,g); CHECK(reboot.readCommittedEntry(scratch,out,42,{77,2,1},1,validator,yes) && out==expected);
	CHECK(p.operations==operations && p.entries==p.leaves && !p.active);
}
int main(){ testService(); testEdit(); testCommittedRead(); testCommittedEntryRead(); std::cout<<"history reserved service tests PASS\n"; }
