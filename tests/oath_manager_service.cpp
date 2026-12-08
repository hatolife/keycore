#include <manager_service.hpp>
#include <manager_vault_snapshot.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
constexpr std::size_t N=1409;
struct Dummy {};
// 実スナップショットCodecと保存結果の模擬。暗号・Flash・アンカーの試験ではない。
struct Store {
	using Format=VaultSnapshot<N,3>; using Records=Format::Records;
	Format format{{{{1,32},{2,OathRecordBytes},{3,OathRecordBytes}}}};
	SecretBuffer<N> image;
	std::uint32_t generation=0; OwnerLogWrite result=OwnerLogWrite::Saved; bool fault=false, revoke=false; bool& permit;
	explicit Store(bool& p):permit(p){}
	template<class A,class G> bool load(SecretBuffer<N>& out,std::uint32_t& gen,const SecretBuffer<32>&,A&,G guard){ if(fault || !generation || !guard()){ return false; } std::copy_n(image.data(),N,out.data()); gen=generation; return true; }
	bool decode(Records& records,const SecretBuffer<N>& snapshot){ return format.decode(records,snapshot); }
	template<class A,class R,class G> OwnerLogWrite provision(const SecretBuffer<32>&,const Records& records,A&,R&,G guard){ if(generation){ return OwnerLogWrite::Conflict; } if(!guard() || !format.encode(image,records)){ return OwnerLogWrite::Failed; } generation=1; return OwnerLogWrite::Saved; }
	template<class A,class R,class G> OwnerLogWrite replace(std::uint32_t expected,const SecretBuffer<32>&,const Records& records,A&,R&,G guard){
		if(fault){ return OwnerLogWrite::Uncertain; } if(expected!=generation){ return OwnerLogWrite::Conflict; } if(!guard()){ return OwnerLogWrite::Denied; }
		if(result==OwnerLogWrite::Saved || result==OwnerLogWrite::Uncertain){ CHECK(format.encode(image,records)); ++generation; }
		if(result==OwnerLogWrite::Uncertain){ fault=true; } if(revoke){ permit=false; } return result;
	}
};
// 完了通知は模擬USBとし、通常入力排他・実TinyUSB接続は別途試験する。
struct HidPort {
	std::uint64_t& usb; bool held=false; unsigned count=0; std::uint64_t ticket=0; std::array<std::uint8_t,32> reports{};
	explicit HidPort(std::uint64_t& s):usb(s){}
	bool blocked() const{ return held; }
	bool acquire(std::uint64_t s){ if(held || !s || s!=usb){ return false; } held=true; return true; }
	bool live(std::uint64_t s){ return held && s==usb; }
	std::uint64_t submit(std::uint64_t s,std::uint8_t usage){ CHECK(live(s) && count<reports.size()); reports[count++]=usage; return ++ticket; }
	OathHidCompletion completion(std::uint64_t s,std::uint64_t t){ CHECK(live(s) && t==ticket); return OathHidCompletion::Delivered; }
	void finish(std::uint64_t,bool){ held=false; }
	void pollDrain(){}
};
void make(SecretBuffer<OathRecordBytes>& b,char name,OathKind kind){ auto* p=b.data(); p[0]='K'; p[1]='C'; p[2]='O'; p[3]='A'; p[4]=1; p[5]=static_cast<std::uint8_t>(kind); p[7]=6; if(kind==OathKind::Totp){ p[8]=30; } p[10]=20; p[14]=1; p[288]=name; p[544]=1; }
void testPhysical(){
	bool permit=true; Store store(permit); Dummy aead,rng; SecretBuffer<32> dek; const auto guard=[&](){ return permit; };
	OathRegistryVault<N,2,Store,Dummy,Dummy,decltype(guard)> vault(store,dek,aead,rng,guard); CHECK(vault.provisionEmpty({{1,2,3}})==OwnerLogWrite::Saved);
	SecretBuffer<OathRecordBytes> hot,tot; make(hot,'a',OathKind::Hotp); make(tot,'b',OathKind::Totp); std::uint64_t id=0;
	CHECK(vault.insert(1,hot,id)==OwnerLogWrite::Saved && id==1); CHECK(vault.insert(2,tot,id)==OwnerLogWrite::Saved && id==2);
	ManagerAccess access({true,true,true}); ManagerOwnerSession owner(access); ManagerWriteCoordinator coordinator(access,owner); ManagerSecretLifecycle lifecycle(access,owner);
	std::uint64_t ms=100,usb=1; unsigned layer=0; bool eligible=true;
	const auto clock=[&](){ return ms; }; const auto now=[&](){ return static_cast<std::uint32_t>(ms); };
	const auto usbNow=[&](){ return usb; }; const auto layerNow=[&](){ return layer; }; const auto allowed=[&](){ return eligible; };
	const auto calculate=[](std::uint8_t,const std::uint8_t*,std::size_t,std::uint64_t counter,unsigned,std::uint32_t& code){ code=static_cast<std::uint32_t>(counter%1000000); return true; };
	OathManagerService<N,2,Store,Dummy,Dummy,decltype(clock),decltype(calculate)> service(access,owner,coordinator,lifecycle,store,aead,rng,clock,calculate);
	OathKeyBindings<2> bindings; CHECK(bindings.set(0,3,1) && bindings.set(1,3,2)); const std::uint64_t key=1u<<3;
	HidPort port(usb); OathHidSession<HidPort,ManagerWriteCoordinator> hid(port,coordinator);
	bool canAcquire=true;
	const auto sample=[&](std::uint64_t pressed){ ++ms; return service.samplePhysicalHid(bindings,pressed,hid,usbNow,layerNow,allowed,[&](){ return canAcquire; }); };
	bool canPress=false;
	const auto tick=[&](){ return service.tickHid(hid,usbNow,bindings,layerNow,allowed,[&](){ return canPress; }); };
	const auto login=[&](){ const auto n=owner.beginLogin(1,ManagerTransport::VerifiedHttps,now()); CHECK(n && owner.complete(1,n,true,now())); };
	const auto unlock=[&](){ CHECK(lifecycle.unlockFeature(1,now,guard,[](auto&){ return true; })); };
	CHECK(access.select(ManagerMode::Secure,true)); login(); CHECK(lifecycle.configureFeature(true,false,{100000,200000}));
	CHECK(!sample(0) && !sample(key) && !sample(0)); unlock(); CHECK(!sample(key) && !sample(0));
	CHECK(!sample(key)); lifecycle.lockFeature(); unlock(); CHECK(!sample(0) && store.generation==3);
	CHECK(!sample(key)); const auto fido=coordinator.beginFido(); CHECK(fido && coordinator.finishFido(fido)); CHECK(!sample(0) && store.generation==3);
	CHECK(!sample(key)); ++usb; CHECK(!sample(0) && store.generation==3);
	CHECK(!sample(key)); layer=1; CHECK(!sample(0) && store.generation==3); layer=0; CHECK(!sample(0));
	CHECK(!sample(key)); eligible=false; CHECK(!sample(0)); eligible=true; CHECK(!sample(0));
	CHECK(!sample(key)); canAcquire=false; CHECK(!sample(0) && store.generation==3 && !hid.blocked());
	canAcquire=true; CHECK(sample(0) && store.generation==4 && port.count==0 && hid.blocked()); CHECK(!coordinator.beginFido());
	CHECK(tick()==OathHidResult::Pending && port.count==0 && hid.blocked() && !coordinator.beginFido());
	canPress=true; CHECK(tick()==OathHidResult::Pending && port.count==1);
	canPress=false; CHECK(tick()==OathHidResult::Pending && port.count==2 && !port.reports[1]);
	CHECK(tick()==OathHidResult::Pending && port.count==2 && hid.blocked() && store.generation==4);
	canPress=true; for(unsigned i=0;i<10;++i){ CHECK(tick()==OathHidResult::Pending); } CHECK(tick()==OathHidResult::Sent && port.count==12 && !hid.blocked());
	for(unsigned i=0;i<12;i+=2){ CHECK(port.reports[i]==0x27 && !port.reports[i+1]); }
	CHECK(!sample(0) && !sample(key) && !sample(0) && store.generation==4);
	// Manager表示も同じ取得間隔で拒否される。
	CHECK(lifecycle.unlockManager(1,now,guard,[](auto&){ return true; })); ManagerHttpPeer peer{1,access.generation(),ManagerTransport::VerifiedHttps,true,1};
	const auto request=service.prepare(peer,{ManagerWriteKind::ReadOtpCodeFresh,0,1}); CHECK(request); const auto attempt=service.beginReauth(peer,request); CHECK(attempt);
	const auto auth=coordinator.beginAuthentication(1,peer.transport,attempt,now()); CHECK(auth && owner.complete(1,attempt,true,now()) && coordinator.finishAuthentication(auth,true)); OathManagerReply reply;
	CHECK(service.commit(peer,request,reply)==OwnerLogWrite::Failed && store.generation==4);
	ms+=5000; lifecycle.logout(); CHECK(!owner.authenticated(1,now()) && lifecycle.featureLease(now()));
	CHECK(!sample(0) && !sample(key) && sample(0) && store.generation==5); CHECK(tick()==OathHidResult::Pending && port.count==13);
	lifecycle.lockFeature(); CHECK(tick()==OathHidResult::Aborted && port.count==13 && !hid.blocked());
	login(); unlock(); ms+=5000; CHECK(!sample(0) && !sample(key) && sample(0) && store.generation==6); CHECK(bindings.set(0,3,0)); CHECK(tick()==OathHidResult::Aborted && port.count==13);
	CHECK(bindings.set(0,3,1)); ms+=5000; store.result=OwnerLogWrite::Uncertain; CHECK(!sample(0) && !sample(key) && !sample(0) && store.generation==7 && store.fault && !hid.blocked() && port.count==13);
}
int main(){
	bool permit=true; Store store(permit); Dummy aead,rng; SecretBuffer<32> dek; const auto guard=[&](){ return permit; };
	OathRegistryVault<N,2,Store,Dummy,Dummy,decltype(guard)> vault(store,dek,aead,rng,guard); CHECK(vault.provisionEmpty({{1,2,3}})==OwnerLogWrite::Saved);
	ManagerAccess access({true,true,true}); ManagerOwnerSession owner(access); ManagerWriteCoordinator coordinator(access,owner); ManagerSecretLifecycle lifecycle(access,owner);
	std::uint64_t ms=100; auto clock=[&](){ return ms; }; auto now=[&](){ return static_cast<std::uint32_t>(ms); };
	auto calculate=[](std::uint8_t,const std::uint8_t* seed,std::size_t n,std::uint64_t counter,unsigned digits,std::uint32_t& code){ CHECK(n==20 && seed[0]==1 && digits==6); code=static_cast<std::uint32_t>(counter%1000000); return true; };
	using Service=OathManagerService<N,2,Store,Dummy,Dummy,decltype(clock),decltype(calculate)>; Service service(access,owner,coordinator,lifecycle,store,aead,rng,clock,calculate);
	CHECK(access.select(ManagerMode::Secure,true)); ManagerHttpPeer p{1,access.generation(),ManagerTransport::VerifiedHttps,true,1};
	const auto login=owner.beginLogin(1,p.transport,now()); CHECK(login && owner.complete(1,login,true,now()));
	Service::Entries list{}; std::uint32_t gen=0; CHECK(!service.list(p,list,gen));
	CHECK(lifecycle.unlockManager(1,now,guard,[](auto&){ return true; })); CHECK(service.list(p,list,gen) && gen==1);
	OathManagerReply reply; auto auth=[&](std::uint64_t id){ const auto attempt=service.beginReauth(p,id); CHECK(attempt); const auto ticket=coordinator.beginAuthentication(p.channel,p.transport,attempt,now()); CHECK(ticket && owner.complete(p.channel,attempt,true,now()) && coordinator.finishAuthentication(ticket,true)); };
	auto run=[&](OathManagerRequest req,const std::uint8_t* data=nullptr,std::size_t size=0){ const auto id=service.prepare(p,req,data,size); CHECK(id); auth(id); return service.commit(p,id,reply); };
	SecretBuffer<OathRecordBytes> hot,tot; make(hot,'a',OathKind::Hotp); make(tot,'b',OathKind::Totp);
	CHECK(run({ManagerWriteKind::RegisterOtp,1},hot.data(),hot.size())==OwnerLogWrite::Saved && reply.id==1);
	CHECK(run({ManagerWriteKind::RegisterOtp,2},tot.data(),tot.size())==OwnerLogWrite::Saved && reply.id==2);
	CHECK(service.list(p,list,gen) && gen==3 && list[0].id==1 && list[1].id==2);
	CHECK(run({ManagerWriteKind::ReadOtpCodeFresh,0,2})==OwnerLogWrite::Failed && reply.digits==0);
	ms+=5000; CHECK(run({ManagerWriteKind::ReadOtpCodeFresh,0,1})==OwnerLogWrite::Saved && reply.id==1 && reply.digits==6 && std::equal(reply.code.data(),reply.code.data()+6,"000000") && store.generation==4);
	CHECK(run({ManagerWriteKind::ReadOtpCodeFresh,0,1})==OwnerLogWrite::Failed && reply.digits==0 && store.generation==4);
	ms+=5000; CHECK(run({ManagerWriteKind::ReadOtpCodeFresh,0,1,0,0,true})==OwnerLogWrite::Saved && std::equal(reply.code.data(),reply.code.data()+6,"000001") && store.generation==5);
	ms+=5000; const auto sync=service.prepare(p,{ManagerWriteKind::SynchronizeOtpTime,0,0,61000,10}); CHECK(sync); ms+=2000; auth(sync); CHECK(service.commit(p,sync,reply)==OwnerLogWrite::Saved);
	CHECK(run({ManagerWriteKind::ReadOtpCodeFresh,0,2})==OwnerLogWrite::Saved && std::equal(reply.code.data(),reply.code.data()+6,"000002") && store.generation==5);
	std::uint64_t usb=1; HidPort port(usb); OathHidSession<HidPort,ManagerWriteCoordinator> hid(port,coordinator); const auto usbNow=[&](){ return usb; };
	auto prepareHid=[&](std::uint64_t selected){ const auto id=service.prepareHid(p,selected,usb); CHECK(id); auth(id); return id; };
	CHECK(!service.prepare(p,{ManagerWriteKind::RequestOtpHidFresh,0,1}));
	ms+=5000; auto hidId=prepareHid(1); CHECK(!service.commitHid(p,hidId,hid,usbNow) && store.generation==5 && !port.count);
	hidId=prepareHid(1); CHECK(coordinator.physical(1,now())); ++usb; CHECK(!service.commitHid(p,hidId,hid,usbNow) && store.generation==5 && !port.count);
	hidId=prepareHid(1); CHECK(coordinator.physical(2,now())); CHECK(service.commit(p,hidId,reply)==OwnerLogWrite::Denied);
	CHECK(service.commitHid(p,hidId,hid,usbNow) && store.generation==6 && !port.count && hid.blocked()); CHECK(!coordinator.beginFido() && !coordinator.beginRead(now()));
	CHECK(!service.commitHid(p,hidId,hid,usbNow));
	for(unsigned i=0;i<12;++i){ CHECK(service.tickHid(hid,usbNow)==OathHidResult::Pending); }
	CHECK(service.tickHid(hid,usbNow)==OathHidResult::Sent && !hid.blocked() && port.count==12);
	for(unsigned i=0;i<10;i+=2){ CHECK(port.reports[i]==0x27 && !port.reports[i+1]); } CHECK(port.reports[10]==0x1f && !port.reports[11]);
	CHECK(run({ManagerWriteKind::ReadOtpCodeFresh,0,1})==OwnerLogWrite::Failed && store.generation==6 && !reply.digits);
	hidId=prepareHid(1); CHECK(coordinator.physical(3,now())); CHECK(!service.commitHid(p,hidId,hid,usbNow) && store.generation==6 && !hid.blocked());
	CHECK(lifecycle.managerLease(p.channel,now()));
	ms+=5000; hidId=prepareHid(2); CHECK(coordinator.physical(4,now())); CHECK(service.commitHid(p,hidId,hid,usbNow) && store.generation==6);
	CHECK(service.tickHid(hid,usbNow)==OathHidResult::Pending && port.count==13); ++usb;
	CHECK(service.tickHid(hid,usbNow)==OathHidResult::Aborted && port.count==13 && !hid.blocked());
	const auto fido=coordinator.beginFido(); CHECK(fido && coordinator.finishFido(fido));
	CHECK(run({ManagerWriteKind::DeleteOtp,4,1})==OwnerLogWrite::Conflict && store.generation==6);
	CHECK(run({ManagerWriteKind::DeleteOtp,6,1})==OwnerLogWrite::Saved && store.generation==7);
	CHECK(service.list(p,list,gen) && gen==7 && !list[0].id && list[1].id==2);
	ms+=5000; CHECK(run({ManagerWriteKind::ReadOtpCodeFresh,0,1})==OwnerLogWrite::Failed && !reply.digits && !reply.id);
	const auto pending=service.prepare(p,{ManagerWriteKind::DeleteOtp,7,2}); CHECK(pending); auth(pending); lifecycle.lockManager(); CHECK(service.commit(p,pending,reply)==OwnerLogWrite::Denied && store.generation==7);
	CHECK(!service.list(p,list,gen) && !gen && !list[1].id);
	testPhysical();
	std::cout<<"OATH manager service PASS\n";
}
