#include <manager_http_settings_service.hpp>
#include <manager_history_backup_source.hpp>
#include <manager_http_history_read.hpp>
#include <manager_http_history.hpp>
#include <keycore/manager_usb_http.hpp>
#include <keycore/manager_http_router.hpp>
#include <string>
#include <manager_history_write.hpp>
#include "history_approval_store.hpp"
#include "default_keymap.hpp"
#include <history_rp2040_layout.hpp>
#include <cstdlib>
#include <iostream>
#include <vector>
using namespace keycore;
using namespace ss44;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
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
using Store=HistoryApprovalStore<Master,Port>;
using R=StagedStoreResult;
struct Fixture {
	Keymap actions=defaultKeymap();
	DynamicKeymap map{actions.data(),KeyCount,Layers};
	Master master{actions,175,10,60};
	Store store;
	explicit Fixture(Port& port):store(master,map,port){}
	void scan(std::uint32_t now){ master.scan(now,5,[](std::size_t){},[](std::size_t){ return false; },[](std::size_t){}); }
	std::uint32_t revision(){ ConfigPacket p{}; store.diagnostic(p); return imageRead32(p.data()+12); }
	std::uint32_t entry(std::uint8_t index){ ConfigPacket p{},r{}; imageWrite32(p.data()+4,revision()); p[8]=index; CHECK(store.entryDiagnostic(p,r)==0); return imageRead32(r.data()+10); }
	void save(){
		auto yes=[](){ return true; }; CHECK(store.beginStagedSave(map,true,true,yes)==R::Pending);
		R r=R::Pending; for(unsigned i=0;i<110 && r==R::Pending;++i){ r=store.advanceStagedSave(map,yes); } CHECK(r==R::Saved);
	}
};
void testHistoryApply(){
	Port p; Fixture f(p); p.boot=true; CHECK(f.store.restoreAtBoot()); p.boot=false;
	CHECK(f.map.set(0,0,key(4))); f.save(); CHECK(f.revision()==1);
	CHECK(f.map.set(0,0,key(9))); f.scan(0); f.scan(5);
	DanceEntry dance{1,0,{{key(20),{},{}},key(21),1}}; std::array<std::uint8_t,48> image{};
	CHECK(saveDanceImage(f.map,BoardId,&dance,1,image.data(),image.size()) && f.master.applyDanceImage(f.map,image.data(),image.size(),5,true,true));
	f.save(); CHECK(f.revision()==2 && f.master.danceCount()==1);
	HistoryEditRequest request; request.kind=HistoryEditKind::RestoreHistory; request.id=f.entry(1);
	HistoryEditStatus status=HistoryEditStatus::Invalid; std::uint64_t proposal=0;
	auto yes=[](){ return true; }; auto no=[](){ return false; };
	auto prepare=[&](){ return f.store.prepareHistoryEdit({77,1,f.revision()},request,status,proposal,yes); };
	auto confirm=[&](){ return f.store.confirmHistoryEdit({77,1,f.revision()},request,proposal,true,yes); };
	auto evidence=[](){ return HistoryApplyEvidence{5,true,true}; };
	CHECK(f.map.set(0,0,key(10))); CHECK(!prepare() && !proposal); CHECK(f.map.set(0,0,key(9)));
	CHECK(prepare() && status==HistoryEditStatus::Ready && proposal && confirm()==R::Pending);
	CHECK(f.store.beginStagedSave(f.map,true,true,yes)==R::Busy && f.store.advanceStagedSave(f.map,yes)==R::Busy);
	CHECK(f.store.advanceHistory(yes,evidence)==R::Pending);
	CHECK(f.store.advanceHistory(no,evidence)==R::Aborted && f.revision()==2 && f.actions[0].usage==9 && f.master.danceCount()==1);
	CHECK(prepare() && confirm()==R::Pending);
	R r=R::Pending; for(unsigned i=0;i<110 && r==R::Pending;++i){ CHECK(f.actions[0].usage==9 && f.revision()==2); r=f.store.advanceHistory(yes,evidence); }
	CHECK(r==R::Saved && f.revision()==3 && f.actions[0].usage==4 && !f.master.danceCount());
	request.id=f.entry(2); CHECK(prepare() && confirm()==R::Pending);
	r=R::Pending; for(unsigned i=0;i<110 && r==R::Pending;++i){ r=f.store.advanceHistory(yes,[](){ return HistoryApplyEvidence{}; }); }
	CHECK(r==R::CommitUncertain && !f.store.ready() && f.actions[0].usage==4 && !f.master.danceCount());
	CHECK(f.store.beginStagedSave(f.map,true,true,yes)==R::CommitUncertain && !prepare());
	Fixture reboot(p); p.boot=true; CHECK(reboot.store.restoreAtBoot()); p.boot=false;
	CHECK(reboot.revision()==4 && reboot.actions[0].usage==9 && reboot.master.danceCount()==1);
	CHECK(p.entries==p.leaves && !p.active);
}
void testManagerHistoryApproval(){
	Port p; Fixture f(p); p.boot=true; CHECK(f.store.restoreAtBoot()); p.boot=false; f.save();
	ManagerAccess access({true,true,false}); ManagerOwnerSession owner(access); ManagerWriteCoordinator coordinator(access,owner);
	ManagerHistoryWrite<Store> writer(f.store,access,coordinator,77);
	std::uint32_t now=5; auto clock=[&](){ return now; }; auto yes=[](){ return true; }; auto no=[](){ return false; }; auto evidence=[&](){ return HistoryApplyEvidence{now,true,true}; };
	ManagerHttpPeer peer{1,access.generation(),ManagerTransport::Http,true};
	HistoryEditRequest request; request.id=f.entry(0); request.nameLength=1; request.name[0]='x';
	HistoryEditStatus status; std::uint64_t target=0;
	auto prepare=[&](){ return writer.prepareEdit(peer,f.revision(),request,status,target,clock,yes); };
	auto confirm=[&](){ return writer.confirm(peer,target,true,clock,yes); };
	CHECK(!prepare() && !target); CHECK(access.select(ManagerMode::Basic,true)); peer.generation=access.generation();
	CHECK(!writer.prepareEdit(peer,f.revision(),request,status,target,clock,no) && !writer.pending());
	CHECK(prepare() && target && writer.pending()); auto fid=coordinator.beginFido(); CHECK(fid); writer.poll(now); CHECK(!writer.pending() && coordinator.finishFido(fid));
	CHECK(prepare() && target && confirm()==R::Denied && !writer.pending());
	CHECK(prepare() && target && coordinator.physical(1,now)); auto other=peer; other.channel=2;
	CHECK(writer.confirm(other,target,true,clock,yes)==R::Denied && writer.pending());
	CHECK(confirm()==R::Pending && writer.writing() && !coordinator.beginFido());
	CHECK(writer.advance(clock,no,evidence)==R::Aborted && !writer.pending() && f.revision()==1);
	CHECK(prepare() && target && coordinator.physical(2,now) && confirm()==R::Pending);
	R result=R::Pending; for(unsigned i=0;i<110 && result==R::Pending;++i){ result=writer.advance(clock,yes,evidence); }
	CHECK(result==R::Saved && f.revision()==2 && !writer.pending());
	Store::HistoryView view{}; CHECK(writer.prepareResize(peer,f.revision(),{2,2},nullptr,0,view,target,clock,yes) && target && !view.proposal);
	CHECK(coordinator.physical(3,now) && confirm()==R::Pending); result=R::Pending;
	for(unsigned i=0;i<110 && result==R::Pending;++i){ result=writer.advance(clock,yes,evidence); }
	CHECK(result==R::Saved && f.revision()==3 && !writer.pending());
}
void testSecureHistoryApproval(){
	Port p; Fixture f(p); p.boot=true; CHECK(f.store.restoreAtBoot()); p.boot=false; f.save();
	ManagerAccess access({true,true,false},{true,ManagerSettingApproval::Physical,ManagerSettingApproval::Both}); ManagerOwnerSession owner(access); ManagerWriteCoordinator coordinator(access,owner);
	ManagerHistoryWrite<Store> writer(f.store,access,coordinator,77); CHECK(access.select(ManagerMode::Secure,true));
	std::uint32_t now=5; auto clock=[&](){ return now; }; auto yes=[](){ return true; }; auto evidence=[&](){ return HistoryApplyEvidence{now,true,true}; };
	ManagerHttpPeer peer{1,access.generation(),ManagerTransport::VerifiedHttps,true}; HistoryEditRequest request; request.id=f.entry(0); request.nameLength=1; request.name[0]='z';
	HistoryEditStatus status; std::uint64_t target=0;
	auto prepare=[&](){ return writer.prepareEdit(peer,f.revision(),request,status,target,clock,yes); };
	auto confirm=[&](){ return writer.confirm(peer,target,true,clock,yes); };
	CHECK(!prepare()); auto login=owner.beginLogin(peer.channel,peer.transport,now); CHECK(login && owner.complete(peer.channel,login,true,now));
	CHECK(prepare() && target && coordinator.physical(1,now)); CHECK(confirm()==R::Denied && !writer.pending());
	CHECK(prepare() && target); auto auth=writer.beginReauth(peer,target,now); CHECK(auth && owner.complete(peer.channel,auth,true,now));
	CHECK(coordinator.physical(2,now) && confirm()==R::Pending); owner.lock();
	CHECK(writer.advance(clock,yes,evidence)==R::Aborted && !writer.pending() && f.revision()==1);
	auto fid=coordinator.beginFido(); CHECK(fid && coordinator.finishFido(fid));
	login=owner.beginLogin(peer.channel,peer.transport,now); CHECK(login && owner.complete(peer.channel,login,true,now));
	CHECK(prepare() && target); now+=30000; writer.poll(now); CHECK(!writer.pending() && confirm()==R::Denied);
	CHECK(prepare() && target); writer.channelClosed(peer.channel); CHECK(!writer.pending() && !prepare());
}
void testSecureHistoryHttpDelivery(){
	Port p; Fixture f(p); p.boot=true; CHECK(f.store.restoreAtBoot()); p.boot=false; f.save();
	ManagerAccess access({true,true,false},{true,ManagerSettingApproval::Physical,ManagerSettingApproval::Both}); ManagerOwnerSession owner(access); ManagerWriteCoordinator coordinator(access,owner);
	ManagerHistoryWrite<Store> writer(f.store,access,coordinator,77); ManagerHttpHistory<Store> http(writer,access,owner); CHECK(access.select(ManagerMode::Secure,true));
	using S=ManagerHttpStatus;
	std::uint32_t now=5; auto clock=[&](){ return now; }; auto yes=[](){ return true; }; auto evidence=[&](){ return HistoryApplyEvidence{now,true,true}; };
	ManagerHttpPeer peer{1,access.generation(),ManagerTransport::VerifiedHttps,true,1};
	const auto login=owner.beginLogin(peer.channel,peer.transport,now); CHECK(login && owner.complete(peer.channel,login,true,now));
	std::array<std::uint8_t,48> edit{}; imageWrite32(edit.data(),f.revision()); edit[5]=1; imageWrite32(edit.data()+8,f.entry(0)); edit[16]='z';
	std::array<std::uint8_t,8> token{},out{}; std::size_t written=0;
	auto dispatch=[&](const char* path,const std::uint8_t* body,std::size_t size){
		ManagerHttpRequest req{true,{path,std::strlen(path)},{reinterpret_cast<const char*>(body),size}};
		return http.dispatch(req,peer,clock,yes,out.data(),out.size(),written);
	};
	auto prepare=[&](){ ++peer.connection; CHECK(dispatch("/api/v1/history-prepare",edit.data(),edit.size())==S::Ok && written==8 && writer.pending()); token=out; CHECK(!http.responseComplete(peer.connection,true,now)); };
	auto authBegin=[&](){ ++peer.connection; CHECK(dispatch("/api/v1/history-auth-begin",token.data(),token.size())==S::Ok && written==4); const auto auth=imageRead32(out.data()); CHECK(auth && owner.pendingAttempt(peer.channel,auth,now)); return auth; };
	const auto operations=p.operations;
	prepare(); auto auth=authBegin(); const auto lost=peer.connection;
	CHECK(!http.responseComplete(lost-1,false,now) && owner.pendingAttempt(peer.channel,auth,now));
	CHECK(!http.responseComplete(lost,false,now) && !writer.pending() && !owner.pendingAttempt(peer.channel,auth,now) && !owner.complete(peer.channel,auth,true,now));
	CHECK(owner.sessionId(peer.channel,now)==login && p.operations==operations);
	prepare(); auth=authBegin(); CHECK(!http.responseComplete(lost,false,now) && writer.pending() && owner.pendingAttempt(peer.channel,auth,now));
	CHECK(!http.responseComplete(peer.connection,true,now) && owner.complete(peer.channel,auth,true,now));
	CHECK(!http.responseComplete(peer.connection,false,now) && writer.pending() && coordinator.physical(1,now));
	++peer.connection; CHECK(dispatch("/api/v1/history-commit",token.data(),token.size())==S::Ok && out[0]==1 && writer.writing());
	http.advance(clock,yes,evidence); CHECK(p.operations==operations && http.responseComplete(peer.connection,true,now));
	for(unsigned i=0;i<110 && writer.writing();++i){ http.advance(clock,yes,evidence); }
	CHECK(!writer.pending() && f.revision()==2 && p.operations>operations);
}
void testHistoryHttp(){
	Port p; Fixture f(p); p.boot=true; CHECK(f.store.restoreAtBoot()); p.boot=false; f.save();
	ManagerAccess access({true,true,false}); ManagerOwnerSession owner(access); ManagerWriteCoordinator coordinator(access,owner);
	ManagerHistoryWrite<Store> writer(f.store,access,coordinator,77); ManagerHttpHistory<Store> http(writer,access,owner);
	using S=ManagerHttpStatus;
	std::uint32_t now=5; auto clock=[&](){ return now; }; auto yes=[](){ return true; }; auto evidence=[&](){ return HistoryApplyEvidence{now,true,true}; };
	ManagerHttpPeer peer{1,access.generation(),ManagerTransport::Http,true}; std::array<std::uint8_t,48> edit{}; std::array<std::uint8_t,8> token{},out{}; std::size_t written=0;
	imageWrite32(edit.data(),f.revision()); edit[5]=1; imageWrite32(edit.data()+8,f.entry(0)); edit[16]='x';
	auto dispatch=[&](const char* path,const std::uint8_t* body,std::size_t size,ManagerHttpPeer who,std::size_t cap=8){
		ManagerHttpRequest req{true,{path,std::strlen(path)},{reinterpret_cast<const char*>(body),size}};
		return http.dispatch(req,who,clock,yes,out.data(),cap,written);
	};
	auto prepare=[&](){ const auto r=dispatch("/api/v1/history-prepare",edit.data(),edit.size(),peer); if(r==S::Ok){ CHECK(written==8); token=out; } return r; };
	auto send=[&](const char* path){ return dispatch(path,token.data(),token.size(),peer); };
	auto id=[&](){ std::uint64_t v=0; for(unsigned i=0;i<8;++i){ v|=std::uint64_t(token[i])<<(8*i); } return v; };
	CHECK(prepare()==S::Denied); CHECK(access.select(ManagerMode::Basic,true)); peer.generation=access.generation();
	CHECK(dispatch("/api/v1/history-prepare",edit.data(),47,peer)==S::Invalid && !writer.pending());
	CHECK(dispatch("/api/v1/history-prepare",edit.data(),48,peer,7)==S::Invalid && !writer.pending());
	edit[17]=1; CHECK(prepare()==S::Invalid); edit[17]=0;
	CHECK(prepare()==S::Ok && writer.pending() && coordinator.physical(1,now)); auto other=peer; other.channel=2;
	CHECK(dispatch("/api/v1/history-commit",token.data(),8,other)==S::Denied);
	CHECK(dispatch("/api/v1/history-commit",token.data(),8,peer,0)==S::Invalid && !writer.writing());
	CHECK(send("/api/v1/history-commit")==S::Invalid && !writer.writing());
	const auto operations=p.operations; peer.connection=10;
	CHECK(send("/api/v1/history-commit")==S::Ok && written==1 && out[0]==1 && writer.writing());
	for(unsigned i=0;i<5;++i){ http.advance(clock,yes,evidence); } CHECK(p.operations==operations);
	CHECK(send("/api/v1/history-commit")==S::Conflict);
	auto unrelated=peer; unrelated.connection=11; CHECK(!http.responseComplete(unrelated,id(),true,now) && !http.responseComplete(0,true,now));
	for(unsigned i=0;i<5;++i){ http.advance(clock,yes,evidence); } CHECK(p.operations==operations && writer.writing());
	CHECK(!http.responseComplete(peer,id(),false,now) && !writer.pending());
	CHECK(send("/api/v1/history-status")==S::Ok && out[0]==8 && p.operations==operations);
	peer.connection=12; CHECK(prepare()==S::Ok && coordinator.physical(2,now) && send("/api/v1/history-commit")==S::Ok && out[0]==1);
	CHECK(!http.responseComplete(10,true,now) && !http.responseComplete(11,false,now) && writer.writing());
	CHECK(http.responseComplete(12,true,now) && !http.responseComplete(peer,id(),true,now));
	for(unsigned i=0;i<110 && writer.writing();++i){ http.advance(clock,yes,evidence); }
	CHECK(!writer.pending() && f.revision()==2 && send("/api/v1/history-status")==S::Ok && out[0]==2);
	CHECK(dispatch("/api/v1/history-status",token.data(),8,other)==S::Denied);
	CHECK(send("/api/v1/history-commit")==S::Conflict);
	imageWrite32(edit.data(),f.revision()); edit[16]='y'; CHECK(prepare()==S::Ok && send("/api/v1/history-cancel")==S::Ok && !writer.pending());
	CHECK(send("/api/v1/history-status")==S::Ok && out[0]==8);
	peer.connection=13; CHECK(prepare()==S::Ok && coordinator.physical(3,now) && send("/api/v1/history-commit")==S::Ok && out[0]==1);
	now+=30000; http.advance(clock,yes,evidence); CHECK(!writer.pending() && send("/api/v1/history-status")==S::Ok && out[0]==8 && f.revision()==2);
	http.channelClosed(peer.channel); CHECK(send("/api/v1/history-status")==S::Denied);
}
void testHistoryHttpDelivery(){
	Port p; Fixture f(p); p.boot=true; CHECK(f.store.restoreAtBoot()); p.boot=false; f.save();
	ManagerAccess access({true,true,false}); ManagerOwnerSession owner(access); ManagerWriteCoordinator coordinator(access,owner);
	ManagerHistoryWrite<Store> writer(f.store,access,coordinator,77); ManagerHttpHistory<Store> http(writer,access,owner);
	std::uint32_t now=5; auto clock=[&](){ return now; }; auto yes=[](){ return true; }; auto evidence=[&](){ return HistoryApplyEvidence{now,true,true}; };
	const ManagerHttpRoute routes[]={{&http,ManagerHttpHistory<Store>::matches,
		[](void* ctx,const ManagerHttpRequest& req,const ManagerHttpPeer& peer,std::uint32_t tick,std::uint8_t* out,std::size_t cap,std::size_t& n){ return static_cast<ManagerHttpHistory<Store>*>(ctx)->dispatch(req,peer,[&](){ return tick; },[](){ return true; },out,cap,n); },
		[](void* ctx,const ManagerHttpPeer& peer,std::uint32_t tick){ return static_cast<ManagerHttpHistory<Store>*>(ctx)->permit(peer,tick); },
		[](void* ctx,std::uint64_t id,bool delivered,std::uint32_t tick){ static_cast<ManagerHttpHistory<Store>*>(ctx)->responseComplete(id,delivered,tick); },
		[](void* ctx,std::uint64_t id){ static_cast<ManagerHttpHistory<Store>*>(ctx)->channelClosed(id); }}};
	ManagerHttpRouter<1> router(access,routes);
	struct CloseContext { ManagerHttpRouter<1>& router; std::uint32_t& now; } closeContext{router,now};
	ManagerHttpChannel<> channel(access,"keycore.local","http://keycore.local","https://keycore.local",1024,[](void* ctx,std::uint64_t id){ auto& c=*static_cast<CloseContext*>(ctx); c.router.channelClosed(id,c.now); },&closeContext);
	ManagerHttpExchange<> exchange(channel); int netif=0; ManagerUsbHttp<> port(access,exchange,&netif);
	CHECK(port.syncLink(1,true) && access.select(ManagerMode::Basic,true)); std::string csrf,response; std::uint64_t id=0;
	auto prepareRequest=[&](const std::string& request){
		response.clear(); id=port.accept(&netif,1,ManagerTransport::Http,now); CHECK(id && port.receive(id,now,request.data(),request.size())==ManagerHttpResult::Ok);
		CHECK(port.prepare(id,clock,[](std::uint8_t* b,std::size_t n){ std::memset(b,0x12,n); return true; },[&](const ManagerHttpRequest&,const ManagerHttpPeer& peer,const char* token,char* out,std::size_t cap,std::size_t& n){ CHECK(peer.connection==id); csrf=token; return router.beginUi(peer) && ManagerHttpResponse::header(ManagerHttpStatus::Ok,0,nullptr,out,cap,n); },[&](const ManagerHttpRequest& req,const ManagerHttpPeer& peer,std::uint32_t tick,std::uint8_t* out,std::size_t cap,std::size_t& n){ CHECK(peer.connection==id); return router.dispatch(req,peer,tick,out,cap,n); }));
		auto send=[&](){ return port.send(id,now,[&](const ManagerHttpPeer& peer){ return router.permit(peer,now); },[&](const char* b,std::size_t n){ response.append(b,n); return n; }); };
		for(unsigned i=0;i<100;++i){ const auto r=send(); CHECK(r!=ManagerUsbSendResult::Closed); if(r==ManagerUsbSendResult::AwaitDelivery){ CHECK(response.find("HTTP/1.1 200 OK")==0); return; } } CHECK(false);
	};
	auto finish=[&](bool delivered){ if(delivered){ CHECK(port.delivered(id,now,[&](const ManagerHttpPeer& peer){ return router.permit(peer,now); })); }else{ port.disconnected(id); } return router.responseComplete(id,delivered,now); };
	auto post=[&](const char* path,const std::uint8_t* data,std::size_t size){ prepareRequest(std::string("POST ")+path+" HTTP/1.1\r\nHost: keycore.local\r\nOrigin: http://keycore.local\r\nContent-Length: "+std::to_string(size)+"\r\nContent-Type: application/octet-stream\r\nX-KeyCore-CSRF: "+csrf+"\r\n\r\n"+std::string(reinterpret_cast<const char*>(data),size)); };
	prepareRequest("GET / HTTP/1.1\r\nHost: keycore.local\r\n\r\n"); CHECK(finish(true) && csrf.size()==32);
	std::array<std::uint8_t,48> edit{}; imageWrite32(edit.data(),f.revision()); edit[5]=1; imageWrite32(edit.data()+8,f.entry(0)); edit[16]='z'; std::array<std::uint8_t,8> target{};
	auto begin=[&](std::uint32_t physical){ post("/api/v1/history-prepare",edit.data(),edit.size()); CHECK(response.size()>=8); std::memcpy(target.data(),response.data()+response.size()-8,8); CHECK(finish(true) && coordinator.physical(physical,now)); post("/api/v1/history-commit",target.data(),target.size()); CHECK(writer.writing() && response.back()==1); };
	const auto operations=p.operations;
	post("/api/v1/history-prepare",edit.data(),edit.size()); const auto lostPrepare=id;
	CHECK(writer.pending() && !writer.writing() && !router.responseComplete(id-1,false,now));
	CHECK(!finish(false) && !writer.pending() && p.operations==operations);
	post("/api/v1/history-prepare",edit.data(),edit.size());
	CHECK(id>lostPrepare && writer.pending() && !router.responseComplete(lostPrepare,false,now) && finish(true));
	std::memcpy(target.data(),response.data()+response.size()-8,8);
	post("/api/v1/history-cancel",target.data(),target.size()); CHECK(finish(true) && !writer.pending() && p.operations==operations);
	begin(1); const auto lost=id; for(unsigned i=0;i<5;++i){ http.advance(clock,yes,evidence); } CHECK(p.operations==operations);
	CHECK(!router.responseComplete(id-1,true,now) && !finish(false) && !writer.pending() && p.operations==operations);
	begin(2); CHECK(id>lost && !router.responseComplete(lost,true,now)); for(unsigned i=0;i<5;++i){ http.advance(clock,yes,evidence); } CHECK(p.operations==operations);
	CHECK(finish(true) && !router.responseComplete(id,true,now)); for(unsigned i=0;i<110 && writer.writing();++i){ http.advance(clock,yes,evidence); }
	CHECK(!writer.pending() && f.revision()==2 && p.operations>operations);
}
HistoryApplyEvidence queuedEvidence(){ return {5,true,true}; }
void testQueuedHistoryCommand(){
	Port p; Fixture f(p); p.boot=true; CHECK(f.store.restoreAtBoot()); p.boot=false; f.save(); f.scan(0); f.scan(5);
	std::array<std::uint8_t,48> command{}; imageWrite32(command.data(),f.revision()); command[5]=1; imageWrite32(command.data()+8,f.entry(0)); command[16]='q';
	auto yes=[](){ return true; }; auto no=[](){ return false; };
	auto queue=[&](){ return f.store.queueHistoryCommand(command.data(),command.size(),1,queuedEvidence); };
	auto begin=[&](){ return f.store.beginStagedSave(f.map,true,true,yes); };
	auto advance=[&](){ return f.store.advanceStagedSave(f.map,yes); };
	const auto operations=p.operations;
	CHECK(!f.store.queueHistoryCommand(command.data(),47,1,queuedEvidence)); CHECK(!f.store.queueHistoryCommand(command.data(),48,0,queuedEvidence));
	CHECK(queue() && p.operations==operations); command[16]='z'; CHECK(begin()==R::Pending && p.operations==operations); CHECK(advance()==R::Pending && p.operations==operations);
	CHECK(f.store.advanceStagedSave(f.map,no)==R::Aborted && f.revision()==1 && p.operations==operations);
	command[16]='q'; CHECK(queue() && begin()==R::Pending); f.store.abortStagedSave(); CHECK(f.revision()==1 && !f.store.stagedPending());
	CHECK(queue()); command[16]='z'; CHECK(begin()==R::Pending); R result=R::Pending;
	for(unsigned i=0;i<112 && result==R::Pending;++i){ result=advance(); }
	CHECK(result==R::Saved && f.revision()==2 && !f.store.stagedPending());
	ConfigPacket req{},res{}; imageWrite32(req.data()+4,2); CHECK(f.store.entryName(req,res)==0 && res[8]=='q');
	CHECK(!queue()); command.fill(0); imageWrite32(command.data(),2); command[4]=6; command[5]=2; command[6]=2;
	CHECK(queue() && begin()==R::Pending); result=R::Pending; for(unsigned i=0;i<112 && result==R::Pending;++i){ result=advance(); }
	CHECK(result==R::Saved && f.revision()==3); f.store.diagnostic(res); CHECK(res[5]==2 && res[6]==2);
	CHECK(p.entries==p.leaves && !p.active);
}
void testCommittedHistoryRead(){
	Port p; Fixture f(p); Store::CommittedPayload out{},expected{};
	auto yes=[](){ return true; }; auto no=[](){ return false; };
	auto zero=[&](){ return std::all_of(out.begin(),out.end(),[](std::uint8_t b){ return b==0; }); };
	const HistoryResizeContext context{77,1,1};
	auto read=[&](){ return f.store.readCommittedHistory(context,out,yes); };
	out.fill(0x5a); CHECK(!read() && zero() && p.entries==0);
	p.boot=true; CHECK(f.store.restoreAtBoot()); p.boot=false;
	CHECK(!read() && zero()); CHECK(f.map.set(0,0,key(4))); f.save();
	const auto operations=p.operations; CHECK(read()); expected=out;
	using Codec=HistoryRuntime::Codec;
	HistorySnapshot<Codec::ImageBytes,10> decoded{}; Codec codec(f.map);
	const HistoryCapacityGeometry geometry{Codec::ImageBytes,64,32,256,4096,40960};
	CHECK(decoded.decode(out,BoardId,geometry,codec) && decoded.revision==1 && decoded.count==1 && decoded.entries[0].info.active);
	CHECK(f.map.set(0,0,key(9))); f.scan(0); f.scan(5);
	CHECK(read() && out==expected);
	out.fill(0x5a); CHECK(!f.store.readCommittedHistory({77,1,2},out,yes) && zero());
	out.fill(0x5a); CHECK(!f.store.readCommittedHistory(context,out,no) && zero());
	for(unsigned limit:{2u,3u}){ unsigned calls=0; out.fill(0x5a); CHECK(!f.store.readCommittedHistory(context,out,[&](){ return ++calls<limit; }) && zero()); }
	CHECK(f.store.beginStagedSave(f.map,true,true,yes)==R::Pending);
	out.fill(0x5a); CHECK(!read() && zero()); f.store.abortStagedSave(); CHECK(read() && out==expected);
	std::array<std::uint8_t,48> command{}; imageWrite32(command.data(),1); command[5]=1; imageWrite32(command.data()+8,f.entry(0)); command[16]='q';
	CHECK(f.store.queueHistoryCommand(command.data(),command.size(),1,queuedEvidence));
	out.fill(0x5a); CHECK(!read() && zero()); f.store.abortStagedSave(); CHECK(read() && out==expected);
	p.failLeave=true; out.fill(0x5a); CHECK(!read() && zero() && !f.store.ready()); p.failLeave=false;
	Fixture reboot(p); p.boot=true; CHECK(reboot.store.restoreAtBoot()); p.boot=false;
	CHECK(reboot.store.readCommittedHistory({77,2,1},out,yes) && out==expected && reboot.actions[0].usage==4);
	CHECK(p.operations==operations && p.entries==p.leaves && !p.active);
}
void testCommittedHistoryEntryRead(){
	Port p; Fixture f(p); Store::CommittedEntry out{},expected{};
	auto yes=[](){ return true; }; auto no=[](){ return false; };
	const HistoryResizeContext context{77,1,1};
	auto zero=[&](){ return std::all_of(out.begin(),out.end(),[](std::uint8_t b){ return !b; }); };
	auto read=[&](){ out.fill(0x5a); return f.store.readCommittedHistoryEntry(context,1,out,yes); };
	CHECK(!read() && zero());
	p.boot=true; CHECK(f.store.restoreAtBoot()); p.boot=false;
	CHECK(!read() && zero()); CHECK(f.map.set(0,0,key(4))); f.save();
	const auto operations=p.operations;
	CHECK(read()); expected=out;
	using Codec=HistoryRuntime::Codec; using Snapshot=HistorySnapshot<Codec::ImageBytes,10>;
	Snapshot::Entry entry{}; Codec codec(f.map);
	CHECK(HistoryBackupEntry<Snapshot>::decode(out,BoardId,entry,codec) && entry.info.id==1 && entry.info.active);
	CHECK(f.map.set(0,0,key(9))); f.scan(0); f.scan(5); CHECK(read() && out==expected);
	CHECK(!f.store.readCommittedHistoryEntry(context,1,out,no) && zero());
	CHECK(!f.store.readCommittedHistoryEntry(context,2,out,yes) && zero());
	CHECK(!f.store.readCommittedHistoryEntry({77,1,2},1,out,yes) && zero());
	CHECK(f.store.beginStagedSave(f.map,true,true,yes)==R::Pending);
	CHECK(!read() && zero()); f.store.abortStagedSave(); CHECK(read() && out==expected);
	std::array<std::uint8_t,48> command{}; imageWrite32(command.data(),1); command[5]=1; imageWrite32(command.data()+8,f.entry(0)); command[16]='q';
	CHECK(f.store.queueHistoryCommand(command.data(),command.size(),1,queuedEvidence));
	CHECK(!read() && zero()); f.store.abortStagedSave(); CHECK(read() && out==expected);
	p.failLeave=true; CHECK(!read() && zero() && !f.store.ready()); p.failLeave=false;
	Fixture reboot(p); p.boot=true; CHECK(reboot.store.restoreAtBoot()); p.boot=false;
	CHECK(reboot.store.readCommittedHistoryEntry({77,2,1},1,out,yes) && out==expected);
	CHECK(p.operations==operations && p.entries==p.leaves && !p.active);
}
void testHistoryRead(){
	Port port; Fixture f(port); port.boot=true; CHECK(f.store.restoreAtBoot()); port.boot=false; f.save();
	ManagerAccess access({true,true,false}); ManagerOwnerSession owner(access); ManagerWriteCoordinator coordinator(access,owner);
	ManagerHttpHistoryRead<Store> api(f.store,access,owner,coordinator);
	const ManagerHttpRoute routes[]={api.route()}; ManagerHttpRouter<1> router(access,routes);
	using S=ManagerHttpStatus; using T=ManagerTransport; using M=ManagerMode;
	std::uint32_t now=5; ManagerHttpPeer peer{1,access.generation(),T::Http,true};
	ConfigPacket request{},output{}; request[0]=1; request[1]=20; request[2]=13; std::size_t written=0;
	auto call=[&](std::size_t size=16){ ++peer.connection; const char path[]="/api/v1/history-diagnostic"; const ManagerHttpRequest req{true,{path,sizeof(path)-1},{reinterpret_cast<const char*>(request.data()),size}}; return router.dispatch(req,peer,now,output.data(),output.size(),written); };
	auto finish=[&](bool ok=true){ return router.responseComplete(peer.connection,ok,now); };
	auto select=[&](M mode,T transport){ CHECK(access.select(mode,true)); peer.generation=access.generation(); peer.transport=transport; };
	const auto operations=port.operations;
	CHECK(call()==S::Denied && !written); select(M::Basic,T::Http);
	CHECK(call(15)==S::Invalid && !written && finish());
	request[4]=1; CHECK(call()==S::Invalid && finish()); request[4]=0;
	CHECK(call()==S::Ok && written==16 && output[0]==1 && output[1]==20 && output[2]==13 && !output[3] && output[4]==3 && output[8]==1 && imageRead32(output.data()+12)==1 && finish());
	request[1]=21; imageWrite32(request.data()+4,1); CHECK(call()==S::Ok && written==16 && imageRead32(output.data()+10)==f.entry(0) && finish());
	request[1]=22; CHECK(call()==S::Ok && written==16 && finish());
	request[9]=4; CHECK(call()==S::Invalid && finish()); request[9]=0;
	imageWrite32(request.data()+4,2); CHECK(call()==S::Conflict && !written && finish()); imageWrite32(request.data()+4,1);
	const auto fid=coordinator.beginFido(); CHECK(fid && call()==S::Busy && finish() && coordinator.finishFido(fid));
	ManagerWriteTarget target{}; CHECK(coordinator.reserveNew(ManagerWriteKind::Save,peer.channel,peer.transport,now,target));
	CHECK(call()==S::Busy && finish() && coordinator.cancelReservation(target));
	CHECK(port.operations==operations);
	CHECK(call()==S::Ok); auto wrong=peer; ++wrong.connection; CHECK(!router.permit(wrong,now) && router.permit(peer,now));
	CHECK(f.map.set(0,0,key(9))); f.save(); CHECK(!router.permit(peer,now) && !finish());
	CHECK(f.revision()==2); imageWrite32(request.data()+4,2);
	select(M::Secure,T::VerifiedHttps); CHECK(call()==S::Denied && finish());
	const auto login=owner.beginLogin(peer.channel,peer.transport,now); CHECK(login && owner.complete(peer.channel,login,true,now));
	CHECK(call()==S::Ok && router.permit(peer,now)); owner.lock(); CHECK(!router.permit(peer,now) && !finish());
	CHECK(call()==S::Denied && finish());
	const auto again=owner.beginLogin(peer.channel,peer.transport,now); CHECK(again && owner.complete(peer.channel,again,true,now));
	CHECK(call()==S::Ok && finish());
	router.channelClosed(peer.channel,now); CHECK(call()==S::Denied && finish());
	++peer.channel; CHECK(call()==S::Denied && finish());
	CHECK(!port.active && port.entries==port.leaves);
}
void testManagerNormalSave(bool secure){
	Port p; Fixture f(p); p.boot=true; CHECK(f.store.restoreAtBoot()); p.boot=false;
	ManagerSettingPolicy policy{}; if(secure){ policy.save=ManagerSettingApproval::Both; }
	ManagerAccess access({true,true,false},policy); ManagerOwnerSession owner(access); ManagerWriteCoordinator coordinator(access,owner);
	ManagerHistoryWrite<Store> writer(f.store,access,coordinator,77); ManagerHttpHistory<Store> http(writer,access,owner);
	using S=ManagerHttpStatus; std::uint32_t now=5; bool allowed=true; auto clock=[&](){ return now; }; auto guard=[&](){ return allowed; }; auto evidence=[&](){ return HistoryApplyEvidence{now,true,true}; };
	ManagerHttpPeer peer{1,access.generation(),ManagerTransport::Http,true}; std::array<std::uint8_t,8> token{},out{}; std::size_t written=0;
	auto dispatch=[&](const char* path,const std::uint8_t* data,std::size_t n){ ++peer.connection; ManagerHttpRequest req{true,{path,std::strlen(path)},{reinterpret_cast<const char*>(data),n}}; return http.dispatch(req,peer,clock,guard,out.data(),out.size(),written); };
	auto prepare=[&](){ const auto r=dispatch("/api/v1/history-save-prepare",nullptr,0); if(r==S::Ok){ CHECK(written==8); token=out; http.responseComplete(peer.connection,true,now); } return r; };
	auto send=[&](const char* path){ return dispatch(path,token.data(),token.size()); };
	auto commit=[&](){ CHECK(send("/api/v1/history-commit")==S::Ok && written==1); return out[0]; };
	auto advance=[&](){ http.advance(clock,guard,evidence); };
	auto run=[&](){ for(unsigned i=0;i<120 && writer.writing();++i){ advance(); } CHECK(!writer.pending()); };
	auto status=[&](){ CHECK(send("/api/v1/history-status")==S::Ok && written==1); return out[0]; };
	if(secure){
		CHECK(f.map.set(0,0,key(11)) && access.select(ManagerMode::Secure,true)); peer.generation=access.generation(); peer.transport=ManagerTransport::VerifiedHttps;
		CHECK(prepare()==S::Denied); auto login=owner.beginLogin(peer.channel,peer.transport,now); CHECK(login && owner.complete(peer.channel,login,true,now));
		CHECK(prepare()==S::Ok && coordinator.physical(7,now) && commit()==4 && !writer.pending());
		CHECK(prepare()==S::Ok && send("/api/v1/history-auth-begin")==S::Ok && written==4); const auto auth=imageRead32(out.data()); http.responseComplete(peer.connection,true,now);
		CHECK(auth && owner.complete(peer.channel,auth,true,now) && coordinator.physical(8,now) && commit()==1 && http.responseComplete(peer.connection,true,now)); run();
		CHECK(status()==2 && f.revision()==1 && p.operations>0);
	}else{
		CHECK(prepare()==S::Denied); CHECK(access.select(ManagerMode::Basic,true)); peer.generation=access.generation();
		CHECK(dispatch("/api/v1/history-save-prepare",token.data(),1)==S::Invalid);
		CHECK(f.map.set(0,0,key(4))); CHECK(prepare()==S::Ok && commit()==4 && !writer.pending() && !p.operations);
		CHECK(prepare()==S::Ok && coordinator.physical(1,now) && commit()==1); const auto lost=peer.connection;
		for(unsigned i=0;i<5;++i){ advance(); } CHECK(!p.operations && !f.store.stagedPending());
		CHECK(!http.responseComplete(lost,false,now) && !writer.pending() && status()==8);
		CHECK(prepare()==S::Ok && f.map.set(0,0,key(9)) && coordinator.physical(2,now) && commit()==9 && !p.operations);
		CHECK(prepare()==S::Ok && coordinator.physical(3,now) && commit()==1 && http.responseComplete(peer.connection,true,now));
		CHECK(!coordinator.beginFido()); advance(); CHECK(f.store.stagedPending() && !p.operations); run();
		CHECK(status()==2 && f.revision()==1 && p.operations>0);
		const auto saved=p.operations; CHECK(prepare()==S::Ok && coordinator.physical(4,now) && commit()==1 && http.responseComplete(peer.connection,true,now)); run(); CHECK(status()==3 && p.operations==saved);
		CHECK(f.map.set(0,0,key(10)) && prepare()==S::Ok && coordinator.physical(5,now) && commit()==1 && http.responseComplete(peer.connection,true,now));
		advance(); advance(); const auto partial=p.operations; CHECK(partial>saved && f.store.stagedPending());
		CHECK(f.map.set(0,0,key(11))); advance(); CHECK(!writer.pending() && status()==8 && f.revision()==1 && p.operations==partial);
		CHECK(prepare()==S::Ok && coordinator.physical(6,now) && commit()==1 && http.responseComplete(peer.connection,true,now)); advance(); allowed=false; advance(); allowed=true;
		CHECK(!writer.pending() && status()==8 && f.revision()==1 && p.operations==partial);
		CHECK(f.map.set(0,0,key(11)) && prepare()==S::Ok && coordinator.physical(7,now) && commit()==1 && http.responseComplete(peer.connection,true,now)); run();
		CHECK(status()==2 && f.revision()==2);
	}
	Fixture reboot(p); p.boot=true; CHECK(reboot.store.restoreAtBoot()); p.boot=false;
	CHECK(reboot.revision()==f.revision() && reboot.actions[0].usage==11 && p.entries==p.leaves && !p.active);
}
void testCombinedSettingsService(bool secure){
	Port p; Fixture f(p); p.boot=true; CHECK(f.store.restoreAtBoot()); p.boot=false;
	Fixture source(p); CHECK(source.map.set(0,0,key(12))); source.scan(0); source.scan(5);
	DanceEntry dance{1,0,{{key(20),{},{}},key(21),1}}; std::array<std::uint8_t,48> danceImage{};
	CHECK(saveDanceImage(source.map,BoardId,&dance,1,danceImage.data(),danceImage.size()) && source.master.applyDanceImage(source.map,danceImage.data(),danceImage.size(),5,true,true));
	HistoryRuntime runtime(f.master,f.map),src(source.master,source.map); HistoryRuntime::Legacy scratch{}; HistoryRuntime::Image image{},out{}; CHECK(src.capture(scratch,image));
	f.scan(0); f.scan(5);
	ManagerSettingPolicy policy{}; if(secure){ policy.apply=policy.save=ManagerSettingApproval::Both; }
	ManagerAccess access({true,true,false},policy); ManagerOwnerSession owner(access); ManagerWriteCoordinator coordinator(access,owner);
	struct Evidence {
		Fixture& fixture; std::uint32_t now=5; bool allowed=true,remote=true;
		std::uint32_t clock() const{ return now; }
		bool idle(std::uint32_t tick){ return fixture.master.inputsReleased(tick,remote); }
		bool guard(){ return allowed && idle(now); }
		HistoryApplyEvidence current(){ return {now,allowed,idle(now)}; }
	} evidence{f};
	ManagerHttpSettingsService<HistoryRuntime,Store,Evidence> service(runtime,scratch,f.store,evidence,BoardId,77,access,owner,coordinator);
	const ManagerHttpRoute routes[]={service.configurationRoute(),service.historyRoute(),service.historyReadRoute()}; ManagerHttpRouter<3> router(access,routes);
	auto mode=ManagerMode::Basic; auto transport=ManagerTransport::Http; if(secure){ mode=ManagerMode::Secure; transport=ManagerTransport::VerifiedHttps; }
	CHECK(access.select(mode,true)); ManagerHttpPeer peer{1,access.generation(),transport,true}; std::size_t written=0; using S=ManagerHttpStatus;
	auto dispatch=[&](const char* path,const std::uint8_t* data,std::size_t size){ const ManagerHttpRequest req{true,{path,std::strlen(path)},{reinterpret_cast<const char*>(data),size}}; ++peer.connection; return router.dispatch(req,peer,evidence.now,out.data(),out.size(),written); };
	auto finish=[&](bool ok){ return router.responseComplete(peer.connection,ok,evidence.now); };
	std::array<std::uint8_t,8> token{}; ConfigPacket diagnostic{}; diagnostic[0]=1; diagnostic[1]=20;
	auto prepare=[&](const char* path,const std::uint8_t* data,std::size_t size){ CHECK(dispatch(path,data,size)==S::Ok && written==token.size()); std::copy_n(out.data(),token.size(),token.data()); CHECK(finish(true)); };
	auto send=[&](const char* path){ return dispatch(path,token.data(),token.size()); };
	if(secure){
		CHECK(dispatch("/api/v1/configuration-prepare",image.data(),image.size())==S::Denied); finish(true);
		CHECK(dispatch("/api/v1/history-save-prepare",nullptr,0)==S::Denied); finish(true);
		CHECK(dispatch("/api/v1/history-diagnostic",diagnostic.data(),diagnostic.size())==S::Denied); finish(true);
		const auto login=owner.beginLogin(peer.channel,peer.transport,evidence.now); CHECK(login && owner.complete(peer.channel,login,true,evidence.now));
	}
	auto reauth=[&](const char* path){ if(secure){ CHECK(send(path)==S::Ok && written==4); const auto auth=imageRead32(out.data()); CHECK(finish(true) && auth && owner.complete(peer.channel,auth,true,evidence.now)); } };
	prepare("/api/v1/configuration-prepare",image.data(),image.size());
	CHECK(dispatch("/api/v1/history-save-prepare",nullptr,0)==S::Denied); finish(true);
	CHECK(dispatch("/api/v1/history-diagnostic",diagnostic.data(),diagnostic.size())==S::Busy); finish(true);
	reauth("/api/v1/configuration-auth-begin");
	CHECK(coordinator.physical(1,evidence.now) && send("/api/v1/configuration-commit")==S::Ok && finish(true)); CHECK(f.actions[0].usage==12 && f.master.danceCount()==1 && !p.operations);
	CHECK(dispatch("/api/v1/configuration",nullptr,0)==S::Ok && written==image.size() && out==image && finish(true));
	prepare("/api/v1/history-save-prepare",nullptr,0);
	CHECK(dispatch("/api/v1/configuration-prepare",image.data(),image.size())==S::Denied); finish(true);
	reauth("/api/v1/history-auth-begin");
	CHECK(coordinator.physical(2,evidence.now) && send("/api/v1/history-commit")==S::Ok && out[0]==1);
	service.advance(); CHECK(!p.operations && !f.store.stagedPending()); CHECK(!finish(false)); service.advance(); CHECK(!p.operations);
	prepare("/api/v1/history-save-prepare",nullptr,0); reauth("/api/v1/history-auth-begin"); CHECK(coordinator.physical(3,evidence.now) && send("/api/v1/history-commit")==S::Ok && out[0]==1 && finish(true));
	for(unsigned i=0;i<120;++i){ service.advance(); }
	CHECK(send("/api/v1/history-status")==S::Ok && written==1 && out[0]==2 && finish(true) && f.revision()==1 && p.operations);
	CHECK(dispatch("/api/v1/history-diagnostic",diagnostic.data(),diagnostic.size())==S::Ok && written==16 && imageRead32(out.data()+12)==1 && finish(true));
	Fixture reboot(p); p.boot=true; CHECK(reboot.store.restoreAtBoot()); p.boot=false; HistoryRuntime restored(reboot.master,reboot.map);
	CHECK(restored.capture(scratch,out) && out==image && reboot.revision()==1 && p.entries==p.leaves && !p.active);
}
void testBackupSource(){
	Port p; Fixture f(p); p.boot=true; CHECK(f.store.restoreAtBoot()); p.boot=false; f.save();
	const auto operations=p.operations; const auto revision=f.revision(),id=f.entry(0);
	ManagerAccess access({true,true,false}); ManagerOwnerSession owner(access); ManagerWriteCoordinator coordinator(access,owner);
	ManagerHistoryBackupSource<Store> source(f.store,access,owner,coordinator,77);
	ManagerHttpPeer peer{1,access.generation(),ManagerTransport::Http,true}; Store::CommittedEntry scratch{}; std::uint32_t now=5; unsigned calls=0;
	auto clock=[&](){ return now; }; auto zero=[&](){ return std::all_of(scratch.begin(),scratch.end(),[](std::uint8_t b){ return !b; }); };
	auto sink=[&](const Store::CommittedEntry& bytes){ ++calls; CHECK(bytes[0]=='K' && bytes[1]=='C' && bytes[2]=='E' && imageRead32(bytes.data()+16)==id); CHECK(!coordinator.beginFido()); return true; };
	auto begin=[&](){ return source.begin(peer,revision,id,now); };
	auto run=[&](){ scratch.fill(0x5a); const bool ok=source.withEntry(peer,scratch,clock,sink); CHECK(zero()); return ok; };
	CHECK(access.select(ManagerMode::Basic,true)); peer.generation=access.generation(); CHECK(!begin() && !run());
	CHECK(access.select(ManagerMode::Secure,true)); peer.generation=access.generation(); peer.transport=ManagerTransport::VerifiedHttps; CHECK(!begin() && !run());
	const auto login=owner.beginLogin(peer.channel,peer.transport,now); CHECK(login && owner.complete(peer.channel,login,true,now));
	CHECK(begin() && !run() && !calls);
	auto auth=[&](){ const auto attempt=begin(); CHECK(attempt && owner.complete(peer.channel,attempt,true,now)); };
	auth(); auto other=peer; other.channel=2; CHECK(!source.withEntry(other,scratch,clock,sink) && zero()); CHECK(run() && calls==1 && !run());
	auth(); const auto fido=coordinator.beginFido(); CHECK(fido && coordinator.finishFido(fido)); CHECK(!run() && calls==1);
	auth(); now+=30000; CHECK(!run() && calls==1);
	const auto wrong=source.begin(peer,revision+1,id,now); CHECK(wrong && owner.complete(peer.channel,wrong,true,now)); CHECK(!run() && calls==1);
	auth(); CHECK(!source.withEntry(peer,scratch,clock,[&](const Store::CommittedEntry&){ owner.lock(); return true; }) && zero());
	CHECK(p.operations==operations && p.entries==p.leaves && !p.active);
}
int main(){ testBackupSource(); testCombinedSettingsService(false); testCombinedSettingsService(true); testManagerNormalSave(false); testManagerNormalSave(true); testHistoryRead(); testCommittedHistoryRead(); testCommittedHistoryEntryRead(); testQueuedHistoryCommand(); testHistoryHttp(); testHistoryHttpDelivery(); testSecureHistoryHttpDelivery(); testHistoryApply(); testManagerHistoryApproval(); testSecureHistoryApproval(); std::cout<<"SS44 history approval store PASS\n"; }
