#include <history_snapshot_import.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using Snapshot=HistorySnapshot<1952,10>;
using Import=HistorySnapshotImport<Snapshot>;
using S=HistoryImportStatus;
using K=HistoryEntryKind;
const HistoryCapacityGeometry g{1952,64,32,256,4096,40960};
bool validate(std::uint32_t board,const std::uint8_t* p,std::size_t size){ return board==42 && size==1952 && p[0]==42 && p[1] && p[1951]==17; }
struct Fixture {
	Snapshot current{},incoming{},scratch{},decoded{};
	Snapshot::Payload result{},before{},source{};
	Fixture(){
		Snapshot::Image image{}; image[0]=42; image[1]=1; image.back()=17;
		CHECK(current.importLegacy(image,42,{3,3},g,validate)); current.revision=8; current.count=3;
		current.entries[1]=current.entries[0]; current.entries[1].info={2,K::History,false,true,false}; current.entries[1].image[1]=2;
		current.entries[2]=current.entries[0]; current.entries[2].info={9,K::History,false,false,false}; current.entries[2].image[1]=3;
		incoming=current; incoming.revision=77; incoming.entries[0].info.id=100; incoming.entries[1].info.id=101; incoming.entries[2].info.id=102;
	}
	void prepare(){ CHECK(current.encode(before,42,g,validate) && incoming.encode(source,42,g,validate)); result.fill(0x5a); }
	void verify(S expected,S actual){
		CHECK(actual==expected);
		Snapshot::Payload copy{}; CHECK(current.encode(copy,42,g,validate) && copy==before && incoming.encode(copy,42,g,validate) && copy==source);
		if(expected==S::Ready){ CHECK(decoded.decode(result,42,g,validate) && decoded.revision==current.revision+1); }
		else{ CHECK(std::all_of(result.begin(),result.end(),[](std::uint8_t b){ return b==0x5a; })); }
	}
	void whole(S expected){ prepare(); verify(expected,Import::whole(current,incoming,scratch,result,42,current.revision,g,validate)); }
	void single(std::uint32_t from,std::uint32_t to,S expected){ prepare(); verify(expected,Import::single(current,incoming,from,to,scratch,result,42,current.revision,g,validate)); }
};
void testWhole(){
	Fixture f; f.whole(S::Unchanged);
	f.incoming.entries[2].image[1]=4; f.whole(S::Ready); CHECK(f.decoded.entries[0].info.id==1 && f.decoded.entries[1].info.id==2 && f.decoded.entries[2].info.id==10 && f.decoded.entries[2].image[1]==4);
	f.incoming.entries[0].image[1]=5; f.whole(S::Protected); f.incoming.entries[0].image[1]=1;
	f.incoming.entries[1].info.protectedEntry=false; f.whole(S::Protected); f.incoming.entries[1].info.protectedEntry=true;
	f.incoming.entries[2].info.recoveryRequired=true; f.whole(S::Protected); f.incoming.entries[2].info.recoveryRequired=false;
	f.current.entries[2].info.recoveryRequired=true; f.whole(S::Protected); f.current.entries[2].info.recoveryRequired=false;
	f.incoming.limits={2,2}; f.whole(S::Ready); CHECK(f.decoded.limits.history==2 && f.decoded.limits.profiles==2);
	f.current.revision=UINT32_MAX; f.whole(S::CapacityExceeded);
}
void testSingle(){
	Fixture f; f.incoming.entries[2].image[1]=4;
	f.single(102,9,S::Ready); CHECK(f.decoded.count==3 && f.decoded.entries[2].info.id==9 && f.decoded.entries[2].image[1]==4 && f.decoded.entries[1].image==f.current.entries[1].image);
	f.single(102,0,S::Ready); CHECK(f.decoded.count==4 && f.decoded.entries[3].info.id==10);
	f.single(102,2,S::Protected); f.single(100,1,S::Protected); f.single(100,9,S::Conflict); f.single(999,0,S::Conflict);
	f.single(100,0,S::Ready); CHECK(f.decoded.entries[3].info.kind==K::Profile && !f.decoded.entries[3].info.active && f.decoded.entries[0].info.active);
	f.current.limits.history=2; f.single(102,0,S::CapacityExceeded);
	f.incoming.entries[2].info.recoveryRequired=true; f.single(102,9,S::Protected);
}
void testInvalid(){
	Fixture f; f.prepare(); f.verify(S::Conflict,Import::whole(f.current,f.incoming,f.scratch,f.result,42,7,g,validate));
	f.verify(S::Invalid,Import::whole(f.current,f.incoming,f.scratch,f.result,43,8,g,validate));
	f.verify(S::Invalid,Import::whole(f.current,f.incoming,f.current,f.result,42,8,g,validate));
	f.incoming.entries[2].nameLength=1; f.incoming.entries[2].name[0]=0xff;
	CHECK(!f.incoming.encode(f.source,42,g,validate));
	CHECK(Import::whole(f.current,f.incoming,f.scratch,f.result,42,8,g,validate)==S::Invalid && std::all_of(f.result.begin(),f.result.end(),[](std::uint8_t b){ return b==0x5a; }));
	f.incoming.entries[2].name[0]='x'; f.incoming.entries[2].image[0]=0;
	CHECK(Import::whole(f.current,f.incoming,f.scratch,f.result,42,8,g,validate)==S::Invalid);
}
int main(){ testWhole(); testSingle(); testInvalid(); std::cout<<"history snapshot import tests PASS\n"; }
