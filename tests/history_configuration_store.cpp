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
int main(){ testMigration(); std::cout<<"history configuration store tests PASS\n"; }
