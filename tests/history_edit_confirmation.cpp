#include <history_snapshot_resize.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using Snapshot=HistorySnapshot<896,6>;
using E=HistoryEditStatus;
using S=HistorySnapshotResizeStatus;
bool validate(std::uint32_t board,const std::uint8_t* p,std::size_t size){ return board==42 && size==896 && p[0]==42 && p[895]==17; }
void testConfirmation(){
	const HistoryCapacityGeometry g{896,64,32,256,4096,16384};
	const HistoryResizeContext context{100,7,1};
	Snapshot s,scratch; Snapshot::Payload current{},candidate{},modified{}; Snapshot::Image legacy{};
	legacy.front()=42; legacy.back()=17; CHECK(s.importLegacy(legacy,42,{3,3},g,validate)); CHECK(s.encode(current,42,g,validate));
	HistorySnapshotResize<Snapshot> tx; HistoryEditRequest r; r.kind=HistoryEditKind::Rename; r.id=1; r.nameLength=1; r.name[0]='A';
	auto prepare=[&](){ return tx.prepareEdit(current,scratch,42,context,g,r,validate); };
	auto confirm=[&](const Snapshot::Payload& p,HistoryResizeContext c,const HistoryEditRequest& req,std::uint64_t id,bool ok){ return tx.confirmEdit(p,scratch,42,c,g,req,id,ok,candidate,validate); };
	CHECK(prepare()==E::Ready && tx.pending()); auto id=tx.pendingId();
	CHECK(confirm(current,context,r,id,false)==E::Invalid && !tx.pending()); CHECK(confirm(current,context,r,id,true)==E::Invalid);
	CHECK(prepare()==E::Ready && tx.pendingId()!=id); CHECK(confirm(current,context,r,id,true)==E::Conflict);
	CHECK(prepare()==E::Ready); CHECK(confirm(current,{101,7,1},r,tx.pendingId(),true)==E::Conflict);
	CHECK(prepare()==E::Ready); CHECK(confirm(current,{100,8,1},r,tx.pendingId(),true)==E::Conflict);
	CHECK(prepare()==E::Ready); CHECK(confirm(current,{100,7,2},r,tx.pendingId(),true)==E::Conflict);
	CHECK(prepare()==E::Ready); auto other=r; other.name[0]='B'; CHECK(confirm(current,context,other,tx.pendingId(),true)==E::Conflict);
	CHECK(prepare()==E::Ready); modified=current; modified[32+65]=2; CHECK(confirm(modified,context,r,tx.pendingId(),true)==E::Conflict);
	CHECK(prepare()==E::Ready); auto geometry=g; geometry.reservedBytes*=2; CHECK(tx.confirmEdit(current,scratch,42,context,geometry,r,tx.pendingId(),true,candidate,validate)==E::Conflict);
	CHECK(prepare()==E::Ready); id=tx.pendingId(); CHECK(tx.prepare(current,scratch,42,context,g,{3,2},nullptr,0,validate)==S::AwaitingConfirmation && tx.pendingId()!=id);
	CHECK(confirm(current,context,r,tx.pendingId(),true)==E::Invalid && !tx.pending());
	CHECK(tx.prepare(current,scratch,42,context,g,{3,2},nullptr,0,validate)==S::AwaitingConfirmation); id=tx.pendingId(); CHECK(prepare()==E::Ready && tx.pendingId()!=id);
	CHECK(tx.confirm(current,scratch,42,context,g,{3,2},nullptr,0,tx.pendingId(),true,candidate,validate)==S::Invalid && !tx.pending());
	CHECK(prepare()==E::Ready); tx.cancel(); CHECK(!tx.pending());
	CHECK(prepare()==E::Ready); candidate.fill(0x5a); const auto sentinel=candidate; CHECK(confirm(current,context,other,tx.pendingId(),true)==E::Conflict && candidate==sentinel);
	CHECK(prepare()==E::Ready); CHECK(confirm(current,context,r,tx.pendingId(),true)==E::Ready && !tx.pending()); CHECK(scratch.decode(candidate,42,g,validate) && scratch.revision==2 && scratch.entries[0].name[0]=='A'); CHECK(s.decode(current,42,g,validate) && s.revision==1 && !s.entries[0].nameLength);
}
int main(){ testConfirmation(); std::cout<<"history edit confirmation tests PASS\n"; }
