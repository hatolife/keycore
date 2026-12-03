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
int main(){ testService(); std::cout<<"history reserved service tests PASS\n"; }
