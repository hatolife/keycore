#include <history_snapshot_edit.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using Snapshot=HistorySnapshot<1952,10>;
using Edit=HistorySnapshotEdit<Snapshot>;
using E=HistoryEditKind;
using S=HistoryEditStatus;
using K=HistoryEntryKind;
const HistoryCapacityGeometry g{1952,64,32,256,4096,40960};
bool validate(std::uint32_t board,const std::uint8_t* p,std::size_t size){ return board==42 && size==1952 && p[0]==42 && p[1]>0 && p[1951]==17; }
struct Test {
	Snapshot s{},scratch{};
	Snapshot::Payload current{},candidate{};
	Test(){
		Snapshot::Image image{}; image[0]=42; image[1]=1; image.back()=17;
		CHECK(s.importLegacy(image,42,{3,3},g,validate)); s.revision=4;
		for(unsigned i=1;i<4;++i){ s.entries[i]=s.entries[0]; s.entries[i].info={i+1,K::History,false,false,false}; s.entries[i].image[1]=static_cast<std::uint8_t>(i+1); }
		s.count=4; CHECK(s.encode(current,42,g,validate));
	}
	S edit(const HistoryEditRequest& r){ return Edit::build(current,scratch,42,s.revision,g,r,candidate,validate); }
	void accept(){ CHECK(s.decode(candidate,42,g,validate)); current=candidate; }
	void reject(const HistoryEditRequest& r,S expected){ candidate.fill(0x5a); const auto before=current; CHECK(edit(r)==expected); CHECK(current==before && std::all_of(candidate.begin(),candidate.end(),[](std::uint8_t b){ return b==0x5a; })); }
	void resetCurrent(){ CHECK(s.encode(current,42,g,validate)); }
};
HistoryEditRequest request(E kind,std::uint32_t id){ HistoryEditRequest r; r.kind=kind; r.id=id; return r; }
HistoryEditRequest named(E kind,std::uint32_t id){ auto r=request(kind,id); r.nameLength=3; r.name[0]=0xe5; r.name[1]=0x90; r.name[2]=0x8d; return r; }
void metadata(){
	Test t; auto rename=named(E::Rename,2); CHECK(t.edit(rename)==S::Ready); t.accept(); CHECK(t.s.revision==5 && t.s.entries[1].name==rename.name && t.s.entries[1].image[1]==2);
	t.reject(rename,S::Unchanged);
	for(auto b:{0u,0x1fu,0x80u,0xc0u,0xffu}){ auto r=request(E::Rename,2); r.nameLength=1; r.name[0]=static_cast<std::uint8_t>(b); t.reject(r,S::Invalid); }
	auto bad=rename; bad.nameLength=2; t.reject(bad,S::Invalid); bad=rename; bad.name[3]=1; t.reject(bad,S::Invalid); bad=rename; bad.nameLength=33; t.reject(bad,S::Invalid);
	bad=rename; bad.name={{0xed,0xa0,0x80}}; t.reject(bad,S::Invalid); bad=rename; bad.name={{0xe0,0x80,0x80}}; t.reject(bad,S::Invalid);
	auto protect=request(E::SetProtection,2); protect.protection=true; CHECK(t.edit(protect)==S::Ready); t.accept(); CHECK(t.s.entries[1].info.protectedEntry); t.reject(request(E::Remove,2),S::Protected); t.reject(protect,S::Unchanged);
	protect.protection=false; CHECK(t.edit(protect)==S::Ready); t.accept(); CHECK(!t.s.entries[1].info.protectedEntry);
}
void profile(){
	Test t; auto duplicate=named(E::DuplicateProfile,2); CHECK(t.edit(duplicate)==S::Ready); t.accept(); CHECK(t.s.count==5 && t.s.entries[4].info.id==5 && t.s.entries[4].info.kind==K::Profile && !t.s.entries[4].info.active && t.s.entries[4].image==t.s.entries[1].image);
	t.reject(request(E::DuplicateProfile,2),S::Invalid); t.reject(request(E::SelectProfile,2),S::Invalid);
	CHECK(t.edit(request(E::SelectProfile,5))==S::Ready); t.accept(); CHECK(t.s.entries[4].info.active && !t.s.entries[0].info.active && t.s.entries[0].image[1]==1);
	t.reject(request(E::SelectProfile,5),S::Unchanged); t.reject(request(E::Remove,5),S::Protected);
	CHECK(t.edit(named(E::DuplicateProfile,3))==S::Ready); t.accept(); t.reject(duplicate,S::CapacityExceeded);
	CHECK(t.edit(request(E::Remove,1))==S::Ready); t.accept(); CHECK(t.s.count==5 && t.s.entries[0].info.id==2);
}
void restore(){
	Test t; auto r=request(E::RestoreHistory,3); t.reject(r,S::SelectionRequired);
	r.evict=3; t.reject(r,S::Invalid); r.evict=1; t.reject(r,S::Invalid); r.evict=99; t.reject(r,S::Invalid);
	r.evict=2; t.s.entries[1].info.protectedEntry=true; t.resetCurrent(); t.reject(r,S::Protected);
	t.s.entries[1].info.protectedEntry=false; t.s.entries[1].info.recoveryRequired=true; t.resetCurrent(); t.reject(r,S::Protected);
	t.s.entries[1].info.recoveryRequired=false; t.s.entries[0].info.protectedEntry=true; t.resetCurrent(); t.reject(r,S::Protected);
	t.s.entries[0].info.protectedEntry=false; t.resetCurrent(); CHECK(t.edit(r)==S::Ready); t.accept(); CHECK(t.s.count==4 && t.s.revision==5 && t.s.entries[0].image[1]==3 && t.s.entries[1].info.id==3 && t.s.entries[1].image[1]==3 && t.s.entries[3].info.id==5 && t.s.entries[3].image[1]==1);
	r.evict=0; t.reject(r,S::Unchanged); r.evict=4; t.reject(r,S::Invalid);
	CHECK(t.edit(request(E::Remove,4))==S::Ready); t.accept(); r=request(E::RestoreHistory,5); r.evict=3; t.reject(r,S::Invalid); r.evict=0; CHECK(t.edit(r)==S::Ready); t.accept(); CHECK(t.s.count==4 && t.s.entries[0].image[1]==1 && t.s.entries[3].image[1]==3);
}
void conflicts(){
	Test t; const auto r=named(E::Rename,1); t.candidate.fill(0x5a); const auto before=t.candidate;
	CHECK(Edit::build(t.current,t.scratch,42,3,g,r,t.candidate,validate)==S::Conflict && t.candidate==before);
	CHECK(Edit::build(t.current,t.scratch,43,4,g,r,t.candidate,validate)==S::Invalid && t.candidate==before);
	CHECK(Edit::build(t.current,t.scratch,42,4,g,r,t.current,validate)==S::Invalid);
	t.reject(request(E::Remove,99),S::Conflict); auto bad=request(E::SelectProfile,1); bad.evict=2; t.reject(bad,S::Invalid); bad.evict=0; bad.protection=true; t.reject(bad,S::Invalid);
	t.s.revision=UINT32_MAX; t.resetCurrent(); t.reject(r,S::CapacityExceeded); t.reject(named(E::DuplicateProfile,1),S::CapacityExceeded);
}
int main(){ metadata(); profile(); restore(); conflicts(); std::cout<<"history snapshot edit tests PASS\n"; }
