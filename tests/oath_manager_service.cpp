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
void make(SecretBuffer<OathRecordBytes>& b,char name,OathKind kind){ auto* p=b.data(); p[0]='K'; p[1]='C'; p[2]='O'; p[3]='A'; p[4]=1; p[5]=static_cast<std::uint8_t>(kind); p[7]=6; if(kind==OathKind::Totp){ p[8]=30; } p[10]=20; p[14]=1; p[288]=name; p[544]=1; }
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
	CHECK(run({ManagerWriteKind::DeleteOtp,4,1})==OwnerLogWrite::Conflict && store.generation==5);
	CHECK(run({ManagerWriteKind::DeleteOtp,5,1})==OwnerLogWrite::Saved && store.generation==6);
	CHECK(service.list(p,list,gen) && gen==6 && !list[0].id && list[1].id==2);
	ms+=5000; CHECK(run({ManagerWriteKind::ReadOtpCodeFresh,0,1})==OwnerLogWrite::Failed && !reply.digits && !reply.id);
	const auto pending=service.prepare(p,{ManagerWriteKind::DeleteOtp,6,2}); CHECK(pending); auth(pending); lifecycle.lockManager(); CHECK(service.commit(p,pending,reply)==OwnerLogWrite::Denied && store.generation==6);
	CHECK(!service.list(p,list,gen) && !gen && !list[1].id);
	std::cout<<"OATH manager service PASS\n";
}
