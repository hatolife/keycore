#include <history_snapshot_resize.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using Snapshot=HistorySnapshot<896,6>;
using S=HistorySnapshotResizeStatus;
bool validate(std::uint32_t board,const std::uint8_t* p,std::size_t size){ return board==42 && size==896 && p[0]==42 && p[895]==17; }
void testResize(){
	const HistoryCapacityGeometry g{896,64,32,256,4096,16384};
	Snapshot s,scratch; Snapshot::Payload current{},candidate{},modified{}; Snapshot::Image legacy{};
	legacy.front()=42; legacy.back()=17; CHECK(s.importLegacy(legacy,42,{3,3},g,validate));
	s.entries[1]=s.entries[0]; s.entries[1].info={2,HistoryEntryKind::History,false,true,false};
	s.entries[2]=s.entries[0]; s.entries[2].info={3,HistoryEntryKind::History,false,false,false}; s.count=3;
	CHECK(s.encode(current,42,g,validate));
	HistorySnapshotResize<Snapshot> tx; const std::uint32_t chosen[]={3},protectedId[]={2};
	auto prepare=[&](HistoryLimits limits,const std::uint32_t* ids=nullptr,std::size_t n=0){ return tx.prepare(current,scratch,42,7,g,limits,ids,n,validate); };
	CHECK(prepare({3,3})==S::Unchanged && !tx.pending());
	CHECK(prepare({0,3})==S::Protected);
	CHECK(prepare({1,3})==S::SelectionRequired);
	CHECK(prepare({1,3},protectedId,1)==S::Protected);
	CHECK(prepare({4,3})==S::CapacityExceeded);
	CHECK(prepare({1,3},chosen,1)==S::AwaitingConfirmation && tx.pending());
	CHECK(tx.confirm(current,7,tx.pendingId(),false,candidate)==S::Invalid && !tx.pending());
	CHECK(tx.confirm(current,7,tx.pendingId(),true,candidate)==S::Invalid);
	CHECK(prepare({1,3},chosen,1)==S::AwaitingConfirmation);
	CHECK(tx.confirm(current,8,tx.pendingId(),true,candidate)==S::Conflict);
	CHECK(prepare({1,3},chosen,1)==S::AwaitingConfirmation);
	modified=current; modified[8]=2;
	CHECK(tx.confirm(modified,7,tx.pendingId(),true,candidate)==S::Conflict);
	CHECK(prepare({1,3},chosen,1)==S::AwaitingConfirmation);
	const auto stale=tx.pendingId(); CHECK(prepare({1,3},chosen,1)==S::AwaitingConfirmation && tx.pendingId()!=stale);
	CHECK(tx.confirm(current,7,stale,true,candidate)==S::Conflict);
	CHECK(prepare({1,3},chosen,1)==S::AwaitingConfirmation);
	CHECK(tx.confirm(current,7,tx.pendingId(),true,candidate)==S::Ready && !tx.pending());
	CHECK(scratch.decode(candidate,42,g,validate));
	CHECK(scratch.revision==2 && scratch.count==2 && scratch.limits.history==1 && scratch.entries[0].info.active && scratch.entries[1].info.id==2 && scratch.entries[1].info.protectedEntry);
	CHECK(s.decode(current,42,g,validate) && s.count==3 && s.revision==1);
	CHECK(prepare({3,2})==S::AwaitingConfirmation); tx.cancel(); CHECK(tx.confirm(current,7,tx.pendingId(),true,candidate)==S::Invalid);
}
int main(){ testResize(); std::cout<<"history snapshot resize tests PASS\n"; }
