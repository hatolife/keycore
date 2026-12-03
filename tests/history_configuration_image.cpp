#include <history_backup_entry.hpp>
#include <history_configuration_image.hpp>
#include <history_capacity.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
void testConfigurationImage(){
	std::array<Action,220> actions{}; DynamicKeymap map(actions.data(),44,5);
	using Codec=HistoryConfigurationImage<896,32>; Codec codec(map);
	static_assert(Codec::ImageBytes==1952,"SS44 history image size");
	constexpr std::uint32_t board=7;
	Codec::Legacy old{}; CHECK(map.set(0,0,key(4)) && saveKeymap(map,board,old.data(),old.size()));
	Codec::Image image{}; CHECK(codec.fromLegacy(board,old,image));
	Codec::View v{}; CHECK(codec.view(board,image.data(),image.size(),v));
	CHECK(v.keymapSize==old.size() && v.danceSize==16 && std::equal(old.begin(),old.end(),v.keymap));
	std::size_t n=99; CHECK(loadDanceImage(map,board,v.dance,v.danceSize,nullptr,0,n) && n==0);
	const auto migrated=image;
	auto bad=old; bad[12]^=1; CHECK(!codec.fromLegacy(board,bad,image) && image==migrated);
	auto invalid=[&](std::size_t offset,std::uint8_t value){ auto altered=migrated; altered[offset]=value; CHECK(!codec.view(board,altered.data(),altered.size(),v) && !v.keymap && !v.dance); };
	invalid(0,0); invalid(4,2); invalid(5,1); invalid(8,0); invalid(12,0); invalid(13,255); invalid(16,0); invalid(16+896,0); invalid(image.size()-1,1);
	CHECK(!codec(0,image.data(),image.size()) && !codec(board+1,image.data(),image.size()) && !codec(board,image.data(),image.size()-1));
	std::array<DanceEntry,33> entries{};
	for(std::size_t i=0;i<entries.size();++i){ entries[i].key=static_cast<std::uint16_t>(i); entries[i].binding.count=1; entries[i].binding.taps[0]=key(5); }
	std::array<std::uint8_t,1040> dance{};
	CHECK(saveDanceImage(map,board,entries.data(),32,dance.data(),dance.size()) && codec.pack(board,old,dance.data(),dance.size(),image));
	CHECK(codec.view(board,image.data(),image.size(),v) && v.danceSize==dance.size() && std::equal(dance.begin(),dance.end(),v.dance));
	const auto full=image;
	CHECK(codec.pack(board,old,v.dance,v.danceSize,image) && image==full);
	std::array<DanceEntry,32> loaded{};
	CHECK(loadDanceImage(map,board,dance.data(),dance.size(),loaded.data(),loaded.size(),n) && n==32 && loaded[31].key==31);
	std::array<std::uint8_t,1072> over{};
	CHECK(saveDanceImage(map,board,entries.data(),33,over.data(),over.size()) && !codec.pack(board,old,over.data(),over.size(),image) && image==full);
	dance[15]=1; imageWrite32(dance.data()+dance.size()-4,keymapCrc(dance.data(),dance.size()-4));
	CHECK(!codec.pack(board,old,dance.data(),dance.size(),image) && image==full);
	const HistoryCapacityGeometry g{Codec::ImageBytes,64,32,256,4096,40960};
	CHECK(estimateHistoryCapacity(g,3,3).status==HistoryCapacityStatus::Fits && estimateHistoryCapacity(g,0,10).status==HistoryCapacityStatus::Fits && estimateHistoryCapacity(g,0,11).status==HistoryCapacityStatus::Insufficient);
}
void testHistoryBackupEntry(){
	std::array<Action,220> actions{}; DynamicKeymap map(actions.data(),44,5);
	using Codec=HistoryConfigurationImage<896,32>; Codec codec(map);
	using Snapshot=HistorySnapshot<Codec::ImageBytes,10>; using Backup=HistoryBackupEntry<Snapshot>; using Import=HistorySnapshotImport<Snapshot>; using S=HistoryImportStatus;
	constexpr std::uint32_t board=0x53533434;
	const HistoryCapacityGeometry g{Codec::ImageBytes,64,32,256,4096,40960};
	Snapshot current{},incoming{},scratch{},restored{}; Snapshot::Payload candidate{};
	Codec::Legacy keys{}; Codec::Image active{},prior{};
	CHECK(map.set(0,0,key(4)) && saveKeymap(map,board,keys.data(),keys.size()) && codec.fromLegacy(board,keys,active));
	CHECK(current.importLegacy(active,board,{3,3},g,codec)); incoming=current;
	DanceEntry dance{0,0,{{key(9),{},{}},key(10),1}}; std::array<std::uint8_t,48> data{};
	CHECK(map.set(0,0,key(5)) && saveKeymap(map,board,keys.data(),keys.size()) && saveDanceImage(map,board,&dance,1,data.data(),data.size()) && codec.pack(board,keys,data.data(),data.size(),prior));
	incoming.entries[1]=incoming.entries[0]; incoming.entries[1].info={8,HistoryEntryKind::History,false,true,false}; incoming.entries[1].nameLength=3; incoming.entries[1].name[0]=0xe5; incoming.entries[1].name[1]=0x90; incoming.entries[1].name[2]=0x8d; incoming.entries[1].image=prior; incoming.count=2;
	Backup::Bytes bytes{}; Snapshot::Entry entry{};
	CHECK(Backup::encode(incoming,8,board,g,bytes,codec) && Backup::decode(bytes,board,entry,codec));
	CHECK(entry.image==prior && entry.info.protectedEntry && entry.info.id==8 && entry.name==incoming.entries[1].name);
	CHECK(Import::singleEntry(current,entry,board,0,scratch,candidate,board,1,g,codec)==S::Ready && restored.decode(candidate,board,g,codec));
	CHECK(restored.count==2 && restored.entries[0].image==active && restored.entries[1].image==prior && restored.entries[1].info.id==2 && restored.entries[1].info.protectedEntry);
	CHECK(Import::whole(current,incoming,scratch,candidate,board,1,g,codec)==S::Ready && restored.decode(candidate,board,g,codec) && restored.entries[1].image==prior);
	const auto before=bytes;
	CHECK(!Backup::encode(incoming,99,board,g,bytes,codec) && bytes==before);
	for(auto offset:{0u,3u,4u,8u,12u,20u,22u,56u,80u,96u,992u,2031u}){
		auto bad=bytes; bad[offset]^=0xff; CHECK(!Backup::decode(bad,board,entry,codec) && !entry.info.id);
	}
	auto zeroId=bytes; imageWrite32(zeroId.data()+16,0); CHECK(!Backup::decode(zeroId,board,entry,codec) && !entry.info.id);
	CHECK(!Backup::decode(bytes,board+1,entry,codec) && !entry.info.id);
	CHECK(Backup::decode(bytes,board,entry,codec)); entry.image[16+896+12]^=1;
	CHECK(Import::singleEntry(current,entry,board,0,scratch,candidate,board,1,g,codec)==S::Invalid);
	incoming.entries[0].image.back()=1;
	CHECK(!Backup::encode(incoming,8,board,g,bytes,codec) && bytes==before);
}
int main(){ testConfigurationImage(); testHistoryBackupEntry(); std::cout<<"history configuration image tests PASS\n"; }
