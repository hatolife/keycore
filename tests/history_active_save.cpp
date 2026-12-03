#include <history_store.hpp>
#include <history_configuration_image.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using Codec=HistoryConfigurationImage<896,32>;
using Snapshot=HistorySnapshot<Codec::ImageBytes,10>;
using R=HistoryStoreResult;
using S=HistoryBootSource;
const HistoryCapacityGeometry geometry{Codec::ImageBytes,64,32,256,4096,40960};
template<std::size_t Size> struct Flash {
	std::array<std::array<std::uint8_t,Size>,2> data{};
	unsigned operations=0,markerFailure=0;
	Flash(){ for(auto& slot:data){ slot.fill(0xff); } }
	bool read(unsigned s,std::size_t off,std::uint8_t* out,std::size_t n){ CHECK(s<2 && off+n<=Size); std::copy_n(data[s].data()+off,n,out); return true; }
	bool erase(unsigned s){ CHECK(s<2); data[s].fill(0xff); ++operations; return true; }
	bool eraseSector(unsigned s,std::size_t off){ CHECK(s<2 && off%4096==0 && off+4096<=Size); std::fill_n(data[s].data()+off,4096,0xff); ++operations; return true; }
	bool program(unsigned s,std::size_t off,const std::uint8_t* in,std::size_t n){
		CHECK(s<2 && off%256==0 && n==256 && off+n<=Size); ++operations;
		const bool marker=off==Size-256;
		if(marker && markerFailure==1){ return false; }
		for(std::size_t i=0;i<n;++i){ CHECK((data[s][off+i]&in[i])==in[i]); data[s][off+i]&=in[i]; }
		return !(marker && markerFailure==2);
	}
};
using Store=HistoryStore<Snapshot,256,4096,Flash<20480>,896>;
constexpr unsigned steps=105;
static_assert(Store::bankBytes()==20480,"20KiB bank required");
// 通常保存の全中断境界で現用画像と履歴が同じ確定世代に属することを検証する。
void testActiveSave(){
	std::array<Action,220> actions{}; DynamicKeymap map(actions.data(),44,5); Codec codec(map);
	Codec::Legacy old{},buffer{}; Codec::Image legacy{},first{},second{};
	CHECK(map.set(0,0,key(4)) && saveKeymap(map,42,old.data(),old.size()) && codec.fromLegacy(42,old,legacy));
	auto image=[&](std::uint8_t usage,std::uint8_t danceUsage,Codec::Image& out){
		Codec::Legacy keys{}; DanceEntry dance{1,0,{{key(danceUsage),{},{}},key(5),1}}; std::array<std::uint8_t,48> d{};
		CHECK(map.set(0,0,key(usage)) && saveKeymap(map,42,keys.data(),keys.size()) && saveDanceImage(map,42,&dance,1,d.data(),d.size()) && codec.pack(42,keys,d.data(),d.size(),out));
	};
	image(9,20,first); image(10,22,second);
	Flash<4096> oldFlash; Store::LegacyJournal oldJournal; CHECK(oldJournal.save(oldFlash,old)); const auto original=oldFlash.data;
	Flash<20480> initial; Store init(initial); Snapshot scratch;
	auto yes=[](){ return true; }; auto no=[](){ return false; };
	auto convert=[&](std::uint32_t board,const Codec::Legacy& in,Codec::Image& out){ return codec.fromLegacy(board,in,out); };
	auto begin=[&](Store& store,const Codec::Image& in,S source,std::uint32_t rev){ return store.beginActiveSave(oldJournal,oldFlash,scratch,buffer,in,42,{3,3},source,rev,geometry,codec,convert,yes); };
	auto probe=[&](Store& store){ return store.probe(oldJournal,oldFlash,scratch,buffer,42,{3,3},geometry,codec,convert); };
	auto check=[&](Store& reboot,bool saved){
		CHECK(probe(reboot)==S::Current && scratch.revision==(saved?3u:2u) && scratch.count==(saved?3u:2u));
		CHECK(scratch.entries[0].info.active && scratch.entries[0].image==(saved?second:first));
		CHECK(scratch.entries[1].info.kind==HistoryEntryKind::History && scratch.entries[1].image==legacy);
		if(saved){ CHECK(scratch.entries[2].info.kind==HistoryEntryKind::History && scratch.entries[2].image==first); }
		CHECK(oldFlash.data==original);
	};
	CHECK(begin(init,first,S::Legacy,1)==R::Pending && !initial.operations);
	for(unsigned i=0;i<steps;++i){ CHECK(init.advance(yes)==(i+1==steps?R::Saved:R::Pending)); }
	CHECK(initial.operations==85); check(init,false); const auto baseline=initial.data;
	for(unsigned cut=0;cut<=steps;++cut){
		Flash<20480> flash; flash.data=baseline; Store store(flash);
		CHECK(begin(store,second,S::Current,2)==R::Pending && !flash.operations);
		for(unsigned i=0;i<cut;++i){ const auto before=flash.operations; CHECK(store.advance(yes)==(i+1==steps?R::Saved:R::Pending)); CHECK(flash.operations-before<=1); }
		CHECK(flash.operations==(cut<=84?cut:(cut==steps?85:84))); Store reboot(flash); check(reboot,cut==steps);
	}
	// 最終許可の失効とマーカー書込み結果不明を別々に検査する。
	for(unsigned mode=0;mode<3;++mode){
		Flash<20480> flash; flash.data=baseline; Store store(flash); CHECK(begin(store,second,S::Current,2)==R::Pending);
		for(unsigned i=0;i<steps-1;++i){ CHECK(store.advance(yes)==R::Pending); }
		if(!mode){ CHECK(store.advance(no)==R::Aborted && flash.operations==84); }
		else{ flash.markerFailure=mode; CHECK(store.advance(yes)==R::CommitUncertain && begin(store,second,S::Current,2)==R::Conflict); }
		Store reboot(flash); check(reboot,mode==2);
	}
	// 新形式にコミット痕跡が残る破損では旧領域へ自動復帰しない。
	Flash<20480> damaged; damaged.data=baseline; damaged.data[0][8]^=1; Store reboot(damaged); CHECK(probe(reboot)==S::Invalid && oldFlash.data==original);
}
int main(){ testActiveSave(); std::cout<<"history active save: 106 cut boundaries and 3 commit cases PASS\n"; }
