#include "history_runtime.hpp"
#include "default_keymap.hpp"
#include <dance_feature.hpp>
#include <history_configuration_feature.hpp>
#include <manager_http_configuration.hpp>
#include <keycore/manager_http_router.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
using namespace ss44;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
struct Fixture {
	Keymap actions=defaultKeymap(); DynamicKeymap map{actions.data(),KeyCount,Layers}; Master master{actions,175,10,60}; HistoryRuntime runtime{master,map};
	HistoryRuntime::Legacy scratch{};
	void scan(std::uint32_t now){ master.scan(now,5,[](std::size_t){},[](std::size_t){ return false; },[](std::size_t){}); }
	void configure(unsigned count){
		CHECK(map.set(0,0,key(9))); scan(0); scan(5);
		std::array<DanceEntry,DanceCapacity> entries{}; std::array<std::uint8_t,HistoryRuntime::Codec::MaxDanceBytes> image{};
		for(unsigned i=0;i<count;++i){ auto id=i; if(count==1){ id=KeysPerSide; } entries[i]={static_cast<std::uint16_t>(id),0,{{key(20),{},{}},key(21),1}}; }
		const auto size=danceImageSize(map,count); CHECK(saveDanceImage(map,BoardId,entries.data(),count,image.data(),size) && master.applyDanceImage(map,image.data(),size,5,true,true));
	}
};
void testRoundTrip(){
	for(unsigned count: {0u,1u,32u}){
		Fixture src; src.configure(count); HistoryRuntime::Image image{}; CHECK(src.runtime.capture(src.scratch,image));
		Fixture dst; CHECK(dst.runtime.restoreAtBoot(image) && dst.master.danceCount()==count && dst.actions[0].usage==9);
		HistoryRuntime::Image read{}; CHECK(dst.runtime.capture(dst.scratch,read) && read==image);
		CHECK(!dst.runtime.restoreAtBoot(image));
		if(count){ dst.scan(0); dst.scan(5); dst.master.remote({KeysPerSide,true,6}); dst.master.remote({KeysPerSide,false,7}); CHECK(dst.master.reports().front() && dst.master.reports().front()->keys[0]==20); }
	}
}
void testReject(){
	Fixture src; src.configure(1); HistoryRuntime::Image image{}; CHECK(src.runtime.capture(src.scratch,image));
	for(auto offset: {std::size_t(0),std::size_t(16+12),std::size_t(16+896+12),image.size()-1}){ Fixture dst; auto bad=image; bad[offset]^=1; const auto before=dst.actions[0].usage; CHECK(!dst.runtime.restoreAtBoot(bad) && dst.actions[0].usage==before && !dst.master.danceCount()); CHECK(dst.runtime.restoreAtBoot(image)); }
	Fixture scanned; scanned.scan(0); const auto before=scanned.actions[0].usage; CHECK(!scanned.runtime.restoreAtBoot(image) && scanned.actions[0].usage==before && !scanned.master.danceCount());
	Fixture ticked; ticked.master.tick(0); CHECK(!ticked.runtime.restoreAtBoot(image));
	Fixture remote; remote.master.remote({KeysPerSide,true,1}); CHECK(!remote.runtime.restoreAtBoot(image));
	Keymap map=defaultKeymap(); DynamicKeymap dynamic(map.data(),KeyCount,Layers); std::array<DanceBinding,KeyCount> bindings{}; Master fixed(map,175,10,60,bindings.data()); HistoryRuntime runtime(fixed,dynamic);
	HistoryRuntime::Image invalid=image; CHECK(!runtime.capture(src.scratch,invalid) && invalid[0]==0 && !runtime.restoreAtBoot(image));
}
void testLiveApply(){
	Fixture src; src.configure(1); HistoryRuntime::Image image{}; CHECK(src.runtime.capture(src.scratch,image));
	Fixture dst; HistoryRuntime::Image before{},read{};
	CHECK(dst.runtime.capture(dst.scratch,before));
	auto unchanged=[&](){ CHECK(dst.runtime.capture(dst.scratch,read) && read==before); };
	CHECK(!dst.runtime.apply(image,0,true,true)); unchanged();
	dst.scan(0); dst.scan(5);
	CHECK(!dst.runtime.apply(image,5,false,true)); unchanged();
	CHECK(!dst.runtime.apply(image,5,true,false)); unchanged();
	CHECK(!dst.runtime.apply(image,100,true,true)); unchanged();
	for(auto off:{std::size_t(16+12),std::size_t(16+896+12),image.size()-1}){
		auto bad=image; bad[off]^=1; CHECK(!dst.runtime.apply(bad,5,true,true)); unchanged();
	}
	dst.master.remote({KeysPerSide,true,5}); CHECK(!dst.runtime.apply(image,5,true,true)); unchanged();
	dst.master.remote({KeysPerSide,false,5});
	while(dst.master.reports().front()){ dst.master.reports().pop(); }
	dst.scan(10); dst.scan(15);
	CHECK(dst.runtime.apply(image,15,true,true));
	CHECK(dst.runtime.capture(dst.scratch,read) && read==image && dst.master.danceCount()==1 && dst.actions[0].usage==9);
	CHECK(!dst.runtime.restoreAtBoot(before));
	dst.master.remote({KeysPerSide,true,16}); dst.master.remote({KeysPerSide,false,17});
	CHECK(dst.master.reports().front() && dst.master.reports().front()->keys[0]==20);
}
void testImportFeature(){
	Fixture src; src.configure(1); HistoryRuntime::Image target{}; CHECK(src.runtime.capture(src.scratch,target));
	Fixture dst; dst.scan(0); dst.scan(5); HistoryRuntime::Image before{},read{}; CHECK(dst.runtime.capture(dst.scratch,before));
	Configuration config(dst.map,BoardId); KeymapTransaction<KeyCount*Layers> tx(dst.map,BoardId,100);
	DanceFeature<KeyCount*Layers,DanceCapacity,Master> dance(config,tx,dst.map,dst.master,BoardId,100);
	HistoryConfigurationFeature<decltype(dance),HistoryRuntime> feature(dance,dst.runtime,dst.scratch,BoardId,100);
	auto request=[&](ConfigPacket p,bool remote=true){
		p[0]=1; ConfigPacket r{}; CHECK(feature.set(p.data(),p.size(),1,5,true,dst.master.inputsReleased(5,remote)));
		CHECK(feature.get(r.data(),r.size())==r.size()); return r[3];
	};
	auto op=[&](std::uint8_t code){ ConfigPacket p{}; p[1]=code; return request(p); };
	auto begin=[&](){ ConfigPacket p{}; p[1]=30; imageWrite32(p.data()+4,BoardId); imageWrite32(p.data()+8,target.size()); CHECK(request(p)==0); };
	auto stage=[&](const HistoryRuntime::Image& image){
		begin();
		for(std::size_t off=0;off<image.size();off+=8){ ConfigPacket p{}; p[1]=31; imageWrite32(p.data()+4,off); std::copy_n(image.data()+off,8,p.data()+8); CHECK(request(p)==0); }
	};
	auto unchanged=[&](){ CHECK(dst.runtime.capture(dst.scratch,read) && read==before); };
	auto bad=target; bad.back()^=1; stage(bad); CHECK(!feature.prepareCommit(32) && op(32)!=0); unchanged();
	stage(target); CHECK(op(13)==5 && feature.prepareCommit(32) && feature.verifyCommit(32)); unchanged();
	CHECK(op(33)==0); unchanged();
	stage(target); CHECK(dst.map.set(0,0,key(10)) && !feature.verifyCommit(32) && op(32)==7);
	CHECK(dst.map.set(0,0,defaultKeymap()[0])); unchanged();
	stage(target); ConfigPacket commit{}; commit[1]=32; CHECK(request(commit,false)!=0); unchanged();
	stage(target); CHECK(feature.prepareCommit(32) && feature.verifyCommit(32) && op(32)==0 && op(32)==8);
	CHECK(dst.runtime.capture(dst.scratch,read) && read==target && dst.master.danceCount()==1);
	dst.master.remote({KeysPerSide,true,6}); dst.master.remote({KeysPerSide,false,7}); CHECK(dst.master.reports().front() && dst.master.reports().front()->keys[0]==20);
}
void testHttpRuntime(){
	Fixture src; src.configure(1); HistoryRuntime::Image target{}; CHECK(src.runtime.capture(src.scratch,target));
	Fixture dst; dst.scan(0); dst.scan(5); HistoryRuntime::Image before{},read{}; CHECK(dst.runtime.capture(dst.scratch,before));
	ManagerAccess access({true,true,false}); ManagerOwnerSession owner(access); ManagerWriteCoordinator coordinator(access,owner);
	using Api=ManagerHttpConfiguration<HistoryRuntime>; Api api(dst.runtime,dst.scratch,BoardId,access,coordinator);
	struct Context { Api& api; Fixture& fixture; bool remoteReleased=true; } ctx{api,dst};
	const ManagerHttpRoute routes[]={{&ctx,Api::matches,
		[](void* p,const ManagerHttpRequest& req,const ManagerHttpPeer& peer,std::uint32_t now,std::uint8_t* out,std::size_t cap,std::size_t& written){ auto& c=*static_cast<Context*>(p); return c.api.dispatch(req,peer,now,c.fixture.master.inputsReleased(now,c.remoteReleased),out,cap,written); },
		[](void* p,const ManagerHttpPeer& peer,std::uint32_t now){ return static_cast<Context*>(p)->api.permit(peer,now); },
		[](void* p,std::uint64_t id,bool delivered,std::uint32_t now){ static_cast<Context*>(p)->api.responseComplete(id,delivered,now); },
		[](void* p,std::uint64_t channel){ static_cast<Context*>(p)->api.channelClosed(channel); }}};
	ManagerHttpRouter<1> router(access,routes); CHECK(access.select(ManagerMode::Basic,true));
	ManagerHttpPeer peer{1,access.generation(),ManagerTransport::Http,true}; std::size_t written=0; std::array<std::uint8_t,8> id{}; using S=ManagerHttpStatus;
	auto call=[&](const char* path,const std::uint8_t* data,std::size_t size){ const ManagerHttpRequest req{true,{path,std::strlen(path)},{reinterpret_cast<const char*>(data),size}}; ++peer.connection; return router.dispatch(req,peer,5,read.data(),read.size(),written); };
	auto finish=[&](bool delivered){ return router.responseComplete(peer.connection,delivered,5); };
	auto prepare=[&](){ CHECK(call("/api/v1/configuration-prepare",target.data(),target.size())==S::Ok && written==8); std::copy_n(read.data(),8,id.data()); };
	auto unchanged=[&](){ CHECK(dst.runtime.capture(dst.scratch,read) && read==before); };
	prepare(); CHECK(!finish(false)); unchanged();
	CHECK(call("/api/v1/configuration-commit",id.data(),id.size())==S::Denied); finish(true); unchanged();
	prepare(); CHECK(finish(true) && coordinator.physical(1,5)); ctx.remoteReleased=false;
	CHECK(call("/api/v1/configuration-commit",id.data(),id.size())==S::Busy); finish(true); unchanged(); ctx.remoteReleased=true;
	prepare(); CHECK(finish(true)); const auto fido=coordinator.beginFido(); CHECK(fido && coordinator.finishFido(fido));
	CHECK(call("/api/v1/configuration-commit",id.data(),id.size())==S::Denied); finish(true); unchanged();
	prepare(); CHECK(finish(true) && coordinator.physical(2,5));
	CHECK(call("/api/v1/configuration-commit",id.data(),id.size())==S::Ok && finish(true));
	CHECK(call("/api/v1/configuration",nullptr,0)==S::Ok && written==target.size() && read==target && finish(true));
	CHECK(dst.master.danceCount()==1 && dst.actions[0].usage==9);
	dst.master.remote({KeysPerSide,true,6}); dst.master.remote({KeysPerSide,false,7}); CHECK(dst.master.reports().front() && dst.master.reports().front()->keys[0]==20);
}
int main(){ testRoundTrip(); testReject(); testLiveApply(); testImportFeature(); testHttpRuntime(); std::cout<<"SS44 history runtime PASS\n"; }
