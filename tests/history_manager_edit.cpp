#include <history_manager.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using Snapshot=HistorySnapshot<896,6>;
using E=HistoryEditStatus;
using R=HistoryStoreResult;
const HistoryCapacityGeometry g{896,64,32,256,4096,16384};
bool validate(std::uint32_t board,const std::uint8_t* p,std::size_t size){ return board==42 && size==896 && p[0]==42 && p[895]==17; }
struct Store {
	Snapshot::Payload stored{},reserved{};
	unsigned reads=0,writes=0;
	bool readable=true;
	static constexpr std::size_t bankBytes(){ return 8192; }
	template<class V> bool load(Snapshot& s,std::uint32_t board,const HistoryCapacityGeometry& geo,V v){ ++reads; return readable && s.decode(stored,board,geo,v); }
	template<class V,class G> R beginUpdate(const Snapshot::Payload& before,const Snapshot::Payload& after,Snapshot& s,std::uint32_t board,const HistoryCapacityGeometry& geo,V v,G guard){
		if(!guard()){ return R::Denied; }
		if(before!=stored){ return R::Conflict; }
		CHECK(s.decode(after,board,geo,v)); reserved=after; ++writes; return R::Pending;
	}
};
void testManagerEdit(){
	Store store; Snapshot s,scratch; Snapshot::Image initial{}; Snapshot::Payload image{},candidate{};
	initial.front()=42; initial.back()=17; CHECK(s.importLegacy(initial,42,{3,3},g,validate)); CHECK(s.encode(store.stored,42,g,validate)); const auto original=store.stored;
	HistoryManagerResize<Snapshot,Store> manager(store); const HistoryResizeContext ctx{1,2,1}; HistoryEditRequest req; req.kind=HistoryEditKind::Rename; req.id=1; req.nameLength=1; req.name[0]='A';
	E status=E::Invalid; std::uint64_t id=0; auto yes=[](){ return true; }; auto no=[](){ return false; };
	auto prepare=[&](auto guard){ return manager.prepareEdit(scratch,image,42,ctx,g,req,status,id,validate,guard); };
	auto confirm=[&](auto guard,bool ok=true){ return manager.confirmEdit(scratch,image,candidate,42,ctx,g,req,id,ok,validate,guard); };
	CHECK(!prepare(no) && !id && !store.reads && !store.writes);
	unsigned checks=0; CHECK(!prepare([&](){ return ++checks==1; }) && !id && status==E::Invalid && !store.writes);
	CHECK(prepare(yes) && id && status==E::Ready && !store.writes);
	CHECK(confirm(no)==R::Denied && confirm(yes)==R::Conflict && !store.writes);
	CHECK(prepare(yes) && confirm(yes,false)==R::Conflict && !store.writes);
	CHECK(prepare(yes)); store.readable=false; CHECK(confirm(yes)==R::StorageError); store.readable=true; CHECK(confirm(yes)==R::Conflict);
	CHECK(prepare(yes)); s.entries[0].image[1]=1; CHECK(s.encode(store.stored,42,g,validate)); CHECK(confirm(yes)==R::Conflict && !store.writes); store.stored=original;
	CHECK(prepare(yes)); checks=0; CHECK(confirm([&](){ return ++checks==1; })==R::Denied && !store.writes); CHECK(confirm(yes)==R::Conflict);
	CHECK(prepare(yes)); CHECK(confirm(yes)==R::Pending && store.writes==1 && store.stored==original); CHECK(s.decode(store.reserved,42,g,validate) && s.revision==2 && s.entries[0].name[0]=='A'); CHECK(confirm(yes)==R::Conflict && store.writes==1);
}
int main(){ testManagerEdit(); std::cout<<"history manager edit tests PASS\n"; }
