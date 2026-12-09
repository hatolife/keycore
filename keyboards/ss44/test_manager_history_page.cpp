#include "history_approval_store.hpp"
#include "default_keymap.hpp"
#include <manager_http_settings_service.hpp>
#include <keycore/manager_http_basic_history_page.hpp>
#include <keycore/manager_http_basic_configuration_page.hpp>
#include <keycore/manager_usb_http.hpp>
#include <history_rp2040_layout.hpp>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>
using namespace keycore;
using namespace ss44;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
struct FlashPort {
	Rp2040LayoutEvidence e{0x200000,0x10000000,0x100f3000,0x100f4000,0x10100000,0x10100000,0x10200000,0x10100000,0x10101000};
	std::vector<std::uint8_t> data=std::vector<std::uint8_t>(0x200000,0xff);
	bool active=false,boot=false;
	unsigned operations=0,leaseOps=0;
	bool onCore0() const{ return true; }
	FlashEnter enter(){ CHECK(!active && !boot); active=true; leaseOps=0; return FlashEnter::Acquired; }
	bool leave(){ CHECK(active && leaseOps<=1); active=false; return true; }
	std::size_t capacity(){ return e.capacity; }
	bool layouts(FlashLayout& old,FlashLayout& next){ return (active || boot) && rp2040History48Layout(e,old,next); }
	bool read(std::size_t off,std::uint8_t* out,std::size_t n){ CHECK((active || boot) && off>=0xf4000 && off+n<=0x100000 && n<=4096-off%4096); std::copy_n(data.begin()+off,n,out); return true; }
	bool erase(std::size_t off,std::size_t n){ CHECK(active && ++leaseOps==1 && n==4096 && off>=0xf4000 && off+n<=0xfe000); ++operations; std::fill_n(data.begin()+off,n,0xff); return true; }
	bool program(std::size_t off,const std::uint8_t* in,std::size_t n){ CHECK(active && ++leaseOps==1 && n==256 && off>=0xf4000 && off+n<=0xfe000); ++operations; std::copy_n(in,n,data.begin()+off); return true; }
};
struct Link {
	bool online=true;
	std::uint32_t now=10;
	std::uint8_t seed=0;
	bool ready(){ return online; }
	std::uint32_t clock(){ return now; }
	bool random(std::uint8_t* out,std::size_t n){ std::fill_n(out,n,++seed); return true; }
	bool idle(std::uint32_t){ return true; }
	bool guard(){ return online; }
	HistoryApplyEvidence current(){ return {now,true,true}; }
};
using Store=HistoryApprovalStore<Master,FlashPort>;
using Settings=ManagerHttpSettingsService<HistoryRuntime,Store,Link>;
#ifdef SS44_MANAGER_EDIT_PAGE_TEST
using Page=ManagerHttpBasicConfigurationPage<Link>;
constexpr std::size_t BodyCapacity=4096;
constexpr bool Navigation=true;
#else
using Page=ManagerHttpBasicHistoryPage<Link>;
constexpr std::size_t BodyCapacity=2048;
constexpr bool Navigation=false;
#endif
using Result=ManagerHttpResult;
using Send=ManagerUsbSendResult;
struct Fixture {
	FlashPort flash; Keymap actions=defaultKeymap(); DynamicKeymap map{actions.data(),KeyCount,Layers}; Master master{actions,175,10,60};
	Store store{master,map,flash}; HistoryRuntime runtime{master,map}; HistoryRuntime::Legacy scratch{};
	Link link; ManagerAccess access{{true,true,false}}; ManagerOwnerSession owner{access}; ManagerWriteCoordinator coordinator{access,owner};
	Settings settings{runtime,scratch,store,link,BoardId,77,access,owner,coordinator};
#ifdef SS44_MANAGER_EDIT_PAGE_TEST
	Page page{access,link,settings.configurationRoute(),settings.historyRoute(),settings.historyReadRoute()};
#else
	Page page{access,link,settings.configurationRoute(),settings.historyReadRoute()};
#endif
	int netif=0; unsigned closed=0; std::uint32_t generation=1; std::uint64_t connection=0; std::string token;
	ManagerHttpChannel<> channel{access,"keycore.local","http://keycore.local","https://keycore.local",BodyCapacity,[](void* p,std::uint64_t id){ auto& f=*static_cast<Fixture*>(p); ++f.closed; f.page.channelClosed(id); },this,Navigation};
	#ifdef SS44_MANAGER_EDIT_PAGE_TEST
	ManagerHttpExchange<5120,5120> exchange{channel}; ManagerUsbHttp<5120,5120> usb{access,exchange,&netif};
#else
	ManagerHttpExchange<5120,16384> exchange{channel}; ManagerUsbHttp<5120,16384> usb{access,exchange,&netif};
#endif
	void boot(){
		flash.boot=true; CHECK(store.restoreAtBoot()); flash.boot=false; CHECK(store.ready());
		CHECK(map.set(0,0,key(4))); auto yes=[](){ return true; }; CHECK(store.beginStagedSave(map,true,true,yes)==StagedStoreResult::Pending);
		auto r=StagedStoreResult::Pending; for(unsigned i=0;i<110 && r==StagedStoreResult::Pending;++i){ r=store.advanceStagedSave(map,yes); } CHECK(r==StagedStoreResult::Saved);
		CHECK(map.set(0,0,key(9))); master.scan(0,5,[](std::size_t){},[](std::size_t){ return false; },[](std::size_t){}); master.scan(5,5,[](std::size_t){},[](std::size_t){ return false; },[](std::size_t){});
		DanceEntry dance{1,0,{{key(20),{},{}},key(21),1}}; std::array<std::uint8_t,48> image{};
		CHECK(saveDanceImage(map,BoardId,&dance,1,image.data(),image.size()) && master.applyDanceImage(map,image.data(),image.size(),5,true,true));
		CHECK(usb.syncLink(generation,true)); CHECK(access.select(ManagerMode::Basic,true));
	}
	Result request(const std::string& raw){
		connection=usb.accept(&netif,generation,ManagerTransport::Http,link.now); CHECK(connection);
		const auto cut=raw.size()/2; CHECK(usb.receive(connection,link.now,raw.data(),cut)==Result::Incomplete);
		return usb.receive(connection,link.now,raw.data()+cut,raw.size()-cut);
	}
	bool prepare(){ return usb.prepare(connection,[&](){ return page.clock(); },[&](std::uint8_t* out,std::size_t n){ return page.random(out,n); },[&](const ManagerHttpRequest& r,const ManagerHttpPeer& p,const char* csrf,char* out,std::size_t cap,std::size_t& n,ManagerHttpView* tail){
#ifdef SS44_MANAGER_EDIT_PAGE_TEST
		return page.render(r,p,csrf,out,cap,n,tail);
#else
		(void)tail; return page.render(r,p,csrf,out,cap,n);
#endif
	},[&](const ManagerHttpRequest& r,const ManagerHttpPeer& p,std::uint32_t now,std::uint8_t* out,std::size_t cap,std::size_t& n){ return page.api(r,p,now,out,cap,n); }); }
	Send send(std::string& out){ return usb.send(connection,link.now,[&](const ManagerHttpPeer& p){ return page.permit(p); },[&](const char* p,std::size_t n){ const auto size=std::min<std::size_t>(n,137); out.append(p,size); return size; }); }
	std::string finish(){ std::string out; Send r=Send::Pending; for(unsigned i=0;i<ManagerHttpResponse::MaxStaticBody/137+16 && r==Send::Pending;++i){ r=send(out); } CHECK(r==Send::AwaitDelivery); CHECK(usb.delivered(connection,link.now,[&](const ManagerHttpPeer& p){ return page.permit(p); })); page.responseComplete(connection,true); return out; }
	void open(const std::string& path="/"){
		CHECK(request("GET "+path+" HTTP/1.1\r\nHost: keycore.local\r\n\r\n")==Result::Ok && prepare()); const auto response=finish();
		const std::string marker="name=\"keycore-csrf\" content=\""; const auto pos=response.find(marker); CHECK(pos!=std::string::npos); token=response.substr(pos+marker.size(),32);
#ifdef SS44_MANAGER_EDIT_PAGE_TEST
		if(path=="/history"){ CHECK(response.find("本体履歴・プロファイル")!=std::string::npos && response.find("設定編集に戻る")!=std::string::npos && response.find("configuration-prepare-edit")!=std::string::npos && response.find("RAM試験適用")!=std::string::npos); }else{ CHECK(response.find("configuration-prepare-edit")!=std::string::npos && response.find("SS44 キーマップ編集")!=std::string::npos && response.find(std::string("style-src 'sha256-")+manager_configuration_ui_detail::styleHash+"'")!=std::string::npos && response.size()>5120); }
#else
		CHECK(response.find("/api/v1/configuration")!=std::string::npos && response.find("/api/v1/history-diagnostic")!=std::string::npos && response.size()>5120);
#endif
	}
	Result post(const std::string& path,const std::string& body,const std::string& csrf){ return request("POST /api/v1/"+path+" HTTP/1.1\r\nHost: keycore.local\r\nOrigin: http://keycore.local\r\nContent-Type: application/octet-stream\r\nContent-Length: "+std::to_string(body.size())+"\r\nX-KeyCore-CSRF: "+csrf+"\r\n\r\n"+body); }
	std::string call(const std::string& path,const std::string& body={}){ CHECK(post(path,body,token)==Result::Ok && prepare()); return finish(); }
	static std::string body(const std::string& response,unsigned status){ CHECK(response.find("HTTP/1.1 "+std::to_string(status)+" ")==0); const auto pos=response.find("\r\n\r\n"); CHECK(pos!=std::string::npos); return response.substr(pos+4); }
	static std::string packet(ConfigPacket p){ return {reinterpret_cast<const char*>(p.data()),p.size()}; }
};
#ifdef SS44_MANAGER_EDIT_PAGE_TEST
void testPage(){
	Fixture f; f.boot(); const auto operations=f.flash.operations; f.open();
	const auto baseline=Fixture::body(f.call("configuration"),200);
	const auto meta=Fixture::body(f.call("history-diagnostic",Fixture::packet({1,20,1})),200); CHECK(meta.size()==16 && meta[7]==0 && meta[8]==1 && meta[12]==1);
	const auto entry=Fixture::body(f.call("history-diagnostic",Fixture::packet({1,21,2,0,1})),200); CHECK(entry.size()==16 && entry[14]==3);
	CHECK(Fixture::body(f.call("history-diagnostic",Fixture::packet({1,22,3,0,1})),200).size()==16);
	CHECK(Fixture::body(f.call("history-diagnostic",Fixture::packet({1,23,4})),400).empty());
	const auto fido=f.coordinator.beginFido(); CHECK(fido); CHECK(Fixture::body(f.call("history-diagnostic",Fixture::packet({1,20,5})),503).empty()); CHECK(f.coordinator.finishFido(fido));
	CHECK(f.flash.operations==operations);
	HistoryRuntime::Image draft{}; CHECK(baseline.size()==draft.size()); std::copy(baseline.begin(),baseline.end(),draft.begin());
	auto* keys=draft.data()+HistoryRuntime::Codec::HeaderBytes; keys[12]=10;
	const auto keyBytes=std::tuple_size<HistoryRuntime::Legacy>::value; imageWrite32(keys+keyBytes-4,keymapCrc(keys,keyBytes-4)); CHECK(f.runtime.valid(draft));
	const std::string candidate(reinterpret_cast<const char*>(draft.data()),draft.size());
	auto reserve=[&](){ auto id=Fixture::body(f.call("configuration-prepare-edit",baseline+candidate),200); CHECK(id.size()==8); return id; };
	auto id=reserve(); CHECK(Fixture::body(f.call("configuration-commit",id),403).empty() && f.actions[0].usage==9);
	id=reserve(); CHECK(f.coordinator.physical(1,f.link.now));
	f.master.scan(f.link.now,5,[](std::size_t){},[](std::size_t){ return false; },[](std::size_t){});
	CHECK(Fixture::body(f.call("configuration-commit",id),200).empty());
	CHECK(Fixture::body(f.call("configuration"),200)==candidate && f.actions[0].usage==10);
	CHECK(Fixture::body(f.call("configuration-commit",id),403).empty());
	CHECK(Fixture::body(f.call("configuration-prepare-edit",baseline+candidate),409).empty());
	id=Fixture::body(f.call("configuration-prepare-edit",candidate+baseline),200); CHECK(id.size()==8);
	CHECK(Fixture::body(f.call("configuration-cancel",id),200).empty()); CHECK(Fixture::body(f.call("configuration-commit",id),403).empty());
	for(const auto* path:{"configuration-prepare","configuration-auth-begin","history-save-prepare","history-auth-begin","credentials"}){ CHECK(Fixture::body(f.call(path),404).empty()); }
	// 既存Tap Danceを含む画像を新規割当へ変更し、実Masterへ適用する。
	DanceEntry entries[2]={{1,0,{{key(20),{},{}},key(21),1}},{2,0,{{key(4),key(5),{}},key(6),2}}};
	auto* dance=draft.data()+HistoryRuntime::Codec::HeaderBytes+keyBytes; const auto danceSize=danceImageSize(f.map,2);
	std::fill(dance,draft.data()+draft.size(),0); CHECK(saveDanceImage(f.map,BoardId,entries,2,dance,danceSize)); imageWrite32(draft.data()+12,static_cast<std::uint32_t>(danceSize)); CHECK(f.runtime.valid(draft));
	const std::string next(reinterpret_cast<const char*>(draft.data()),draft.size());
	id=Fixture::body(f.call("configuration-prepare-edit",candidate+next),200); CHECK(id.size()==8 && f.coordinator.physical(2,f.link.now));
	CHECK(Fixture::body(f.call("configuration-commit",id),200).empty() && Fixture::body(f.call("configuration"),200)==next);
	CHECK(f.flash.operations==operations && f.master.danceCount()==2 && f.actions[0].usage==10);
	CHECK(Fixture::body(f.call("history-save-prepare-edit",candidate),403).empty());
	CHECK(Fixture::body(f.call("history-save-prepare-edit",next.substr(1)),400).empty());
	// 保存予約の応答を失った場合、取消まで現用RAMの再読込みを拒否する。
	id=Fixture::body(f.call("history-save-prepare-edit",next),200); CHECK(id.size()==8);
	CHECK(Fixture::body(f.call("configuration"),503).empty());
	CHECK(Fixture::body(f.call("history-cancel",id),200).empty());
	CHECK(Fixture::body(f.call("configuration"),200)==next && f.flash.operations==operations);
	id=Fixture::body(f.call("history-save-prepare-edit",next),200); CHECK(id.size()==8);
	CHECK(Fixture::body(f.call("history-commit",id),200)==std::string(1,4)); CHECK(f.flash.operations==operations);
	id=Fixture::body(f.call("history-save-prepare-edit",next),200); CHECK(id.size()==8 && f.coordinator.physical(3,f.link.now));
	CHECK(Fixture::body(f.call("history-commit",id),200)==std::string(1,1)); CHECK(f.flash.operations==operations);
	for(unsigned i=0;i<110;++i){ f.settings.advance(); }
	CHECK(Fixture::body(f.call("history-status",id),200)==std::string(1,2)); CHECK(f.flash.operations>operations);
	const auto saved=Fixture::body(f.call("history-diagnostic",Fixture::packet({1,20,6})),200); CHECK(saved.size()==16 && saved[7]==1 && saved[8]==1 && saved[12]==2);
	CHECK(Fixture::body(f.call("history-diagnostic",Fixture::packet({1,21,7,0,1})),409).empty());
	// 保存後に別のMasterを構築し、永続画像を復元して確認する。
	Keymap restored=defaultKeymap(); DynamicKeymap restoredMap(restored.data(),KeyCount,Layers); Master restoredMaster(restored,175,10,60); Store restoredStore(restoredMaster,restoredMap,f.flash);
	f.flash.boot=true; CHECK(restoredStore.restoreAtBoot()); f.flash.boot=false;
	HistoryRuntime restoredRuntime(restoredMaster,restoredMap); HistoryRuntime::Image restoredImage{}; CHECK(restoredRuntime.capture(f.scratch,restoredImage)); CHECK(std::string(reinterpret_cast<const char*>(restoredImage.data()),restoredImage.size())==next);
	const auto old=f.token; const auto savedOps=f.flash.operations;
	CHECK(Fixture::body(f.call("ui-close","x"),400).empty() && f.closed==0);
	CHECK(f.request("GET /history HTTP/1.1\r\nHost: keycore.local\r\n\r\n")==Result::Ok && !f.prepare());
	id=Fixture::body(f.call("configuration-prepare-edit",next+baseline),200); CHECK(id.size()==8);
	CHECK(Fixture::body(f.call("ui-close"),200).empty() && f.closed==1);
	f.open("/history"); CHECK(f.token!=old && f.access.mode()==ManagerMode::Basic);
	CHECK(f.post("history-diagnostic",Fixture::packet({1,20,8}),old)==Result::Forbidden);
	CHECK(Fixture::body(f.call("configuration-commit",id),403).empty());
	CHECK(Fixture::body(f.call("history-diagnostic",Fixture::packet({1,20,9})),200).size()==16);
	CHECK(Fixture::body(f.call("ui-close"),200).empty() && f.closed==2);
	f.open(); CHECK(f.flash.operations==savedOps);
}
void testHistoryEdits(){
	Fixture f; f.boot(); f.open("/history");
	std::uint64_t physical=0;
	auto call=[&](const char* path,const std::string& data,unsigned status=200){ return Fixture::body(f.call(path,data),status); };
	auto meta=[&](){ return call("history-diagnostic",Fixture::packet({1,20,1})); };
	auto revision=[&](){ const auto d=meta(); CHECK(d.size()==16); return imageRead32(reinterpret_cast<const std::uint8_t*>(d.data()+12)); };
	auto entry=[&](unsigned index){ ConfigPacket p{1,21,2}; imageWrite32(p.data()+4,revision()); p[8]=index; return call("history-diagnostic",Fixture::packet(p)); };
	auto entryId=[&](unsigned index){ auto e=entry(index); return imageRead32(reinterpret_cast<const std::uint8_t*>(e.data()+10)); };
	auto edit=[&](std::uint8_t kind,std::uint32_t id,const std::string& name={},bool protect=false,std::uint32_t evict=0){
		std::string data(48,'\0'); auto* p=reinterpret_cast<std::uint8_t*>(&data[0]); imageWrite32(p,revision()); p[4]=kind; p[5]=name.size(); p[6]=protect; imageWrite32(p+8,id); imageWrite32(p+12,evict); std::copy(name.begin(),name.end(),p+16); return data;
	};
	auto apply=[&](const std::string& data,const char* route="history-prepare"){
		const auto before=f.flash.operations; const auto rev=revision(); const auto id=call(route,data); CHECK(id.size()==8 && f.flash.operations==before);
		CHECK(f.coordinator.physical(++physical,f.link.now)); CHECK(f.post("history-commit",id,f.token)==Result::Ok && f.prepare());
		f.settings.advance(); CHECK(f.flash.operations==before);
		CHECK(Fixture::body(f.finish(),200)==std::string(1,1) && f.flash.operations==before);
		for(unsigned i=0;i<110;++i){ f.settings.advance(); }
		CHECK(call("history-status",id)==std::string(1,2) && f.flash.operations>before && revision()==rev+1);
	};
	const auto active=entryId(0); CHECK(active && entry(0)[14]==3);
	CHECK(call("history-prepare",edit(0,active,"main"),403).empty()); // RAMの未保存変更を保護する。
	apply(call("configuration",{}),"history-save-prepare-edit");
	CHECK(revision()==2 && meta()[7]==1 && meta()[8]==1);
	const auto committed=call("configuration",{}); const auto trialOps=f.flash.operations;
	std::string select(8,'\0'); auto* selected=reinterpret_cast<std::uint8_t*>(&select[0]); imageWrite32(selected,revision()); imageWrite32(selected+4,entryId(1));
	const auto trial=call("history-image",select); CHECK(trial.size()==committed.size() && trial!=committed && f.flash.operations==trialOps);
	imageWrite32(selected,1); CHECK(call("history-image",select,409).empty()); imageWrite32(selected,revision());
	const auto fido=f.coordinator.beginFido(); CHECK(fido); CHECK(call("history-image",select,503).empty()); CHECK(f.coordinator.finishFido(fido));
	auto ram=[&](const std::string& before,const std::string& after){ const auto id=call("configuration-prepare-edit",before+after); CHECK(id.size()==8 && f.coordinator.physical(++physical,f.link.now)); CHECK(call("configuration-commit",id).empty()); CHECK(call("configuration",{})==after && f.flash.operations==trialOps && revision()==2); };
	ram(committed,trial); CHECK(f.actions[0].usage==4 && f.master.danceCount()==0);
	ram(trial,committed); CHECK(f.actions[0].usage==9 && f.master.danceCount()==1);
	const auto old=f.flash.operations; auto rename=edit(0,active,"main"); const auto id=call("history-prepare",rename); CHECK(id.size()==8 && call("history-commit",id)==std::string(1,4));
	CHECK(f.flash.operations==old && revision()==2);
	// 終了応答を失った場合は旧セッションを維持し、配送完了した終了だけで予約を取り消す。
	const auto abandoned=call("history-prepare",rename); CHECK(abandoned.size()==8 && f.coordinator.physical(++physical,f.link.now));
	const auto previousToken=f.token; const auto previousClosed=f.closed;
	CHECK(f.post("ui-close",{},f.token)==Result::Ok && f.prepare());
	f.usb.disconnected(f.connection); f.page.responseComplete(f.connection,false);
	CHECK(f.closed==previousClosed && f.flash.operations==old);
	CHECK(call("history-status",abandoned)==std::string(1,1));
	CHECK(call("ui-close",{}).empty() && f.closed==previousClosed+1);
	f.open("/history"); CHECK(f.token!=previousToken);
	CHECK(f.post("history-commit",abandoned,previousToken)==Result::Forbidden);
	CHECK(call("history-commit",abandoned,403).empty());
	f.settings.advance(); CHECK(f.flash.operations==old && revision()==2 && call("configuration",{})==committed);
	const auto interrupted=call("history-prepare",rename); CHECK(f.coordinator.physical(++physical,f.link.now));
	CHECK(f.post("history-commit",interrupted,f.token)==Result::Ok && f.prepare());
	f.settings.advance(); CHECK(f.flash.operations==old); f.usb.disconnected(f.connection); f.page.responseComplete(f.connection,false);
	f.settings.advance(); CHECK(f.flash.operations==old && revision()==2);
	apply(rename); CHECK(entry(0)[15]==4);
	CHECK(call("history-prepare",rename,403).empty()); // 旧改訂を拒否する。
	const auto history=entryId(1); CHECK(entry(1)[14]==0);
	apply(edit(2,history,"copy")); CHECK(meta()[8]==2);
	const auto copy=entryId(2); CHECK(entry(2)[14]==1);
	apply(edit(1,copy,{},true)); CHECK(entry(2)[14]==5);
	CHECK(call("history-prepare",edit(5,copy),409).empty()); // 保護した項目は削除しない。
	apply(edit(3,copy)); CHECK(entry(2)[14]==7 && f.actions[0].usage==4 && f.master.danceCount()==0);
	CHECK(call("history-prepare",edit(5,copy),409).empty()); // 現用項目は削除しない。
	apply(edit(3,active)); CHECK(entry(0)[14]==3 && f.actions[0].usage==9 && f.master.danceCount()==1);
	apply(edit(1,copy,{},false)); apply(edit(5,copy)); CHECK(meta()[8]==1);
	apply(edit(4,history)); CHECK(f.actions[0].usage==4 && meta()[7]==2 && f.master.danceCount()==0);
	std::string resize(48,'\0'); auto* p=reinterpret_cast<std::uint8_t*>(&resize[0]); imageWrite32(p,revision()); p[4]=6;p[5]=1;p[6]=3;p[7]=1;imageWrite32(p+8,entryId(2));
	apply(resize); CHECK(meta()[5]==1 && meta()[7]==1);
}
#else
void testPage(){
	Fixture f; f.boot(); const auto operations=f.flash.operations; f.open();
	HistoryRuntime::Image expected{}; CHECK(f.runtime.capture(f.scratch,expected));
	CHECK(Fixture::body(f.call("configuration"),200)==std::string(reinterpret_cast<const char*>(expected.data()),expected.size()));
	const auto meta=Fixture::body(f.call("history-diagnostic",Fixture::packet({1,20,1})),200); CHECK(meta.size()==16 && meta[4]==3 && meta[7]==0 && meta[8]==1 && meta[12]==1);
	const auto entry=Fixture::body(f.call("history-diagnostic",Fixture::packet({1,21,2,0,1})),200); CHECK(entry.size()==16 && entry[14]==3);
	CHECK(Fixture::body(f.call("history-diagnostic",Fixture::packet({1,22,3,0,1})),200).size()==16);
	for(const auto* path:{"keymap","configuration-prepare","configuration-auth-begin","configuration-commit","configuration-cancel","history-prepare","history-save-prepare","history-auth-begin","history-commit","history-cancel","history-status"}){ CHECK(Fixture::body(f.call(path),404).empty()); }
	CHECK(Fixture::body(f.call("configuration","x"),400).empty());
	const auto fido=f.coordinator.beginFido(); CHECK(fido); CHECK(Fixture::body(f.call("configuration"),503).empty()); CHECK(Fixture::body(f.call("history-diagnostic",Fixture::packet({1,20,4})),503).empty()); CHECK(f.coordinator.finishFido(fido));
	CHECK(f.post("configuration",{},std::string(32,'0'))==Result::Forbidden);
	CHECK(f.post("configuration",{},f.token)==Result::Ok && f.prepare()); std::string part; CHECK(f.send(part)==Send::Pending); f.link.online=false; CHECK(f.send(part)==Send::Closed); f.page.responseComplete(f.connection,false); CHECK(part.size()==137);
	const auto old=f.token; ++f.generation; CHECK(!f.usb.syncLink(f.generation,false) && f.closed==1); f.link.online=true; CHECK(f.usb.syncLink(f.generation,true) && f.access.select(ManagerMode::Basic,true)); f.open(); CHECK(f.token!=old && f.post("configuration",{},old)==Result::Forbidden);
	CHECK(Fixture::body(f.call("configuration"),200)==std::string(reinterpret_cast<const char*>(expected.data()),expected.size()));
	CHECK(f.flash.operations==operations && f.master.danceCount()==1 && f.actions[0].usage==9);
}
#endif
int main(){ testPage();
#ifdef SS44_MANAGER_EDIT_PAGE_TEST
	testHistoryEdits();
#endif
	std::cout<<"SS44 Manager page PASS\n";
}
