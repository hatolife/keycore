#include <manager_http_route.hpp>
#include <otp.hpp>
#include <manager_vault_snapshot.hpp>
#include <cstdlib>
#include <iostream>
#include <string>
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
int main(int argc,char** argv){
	using S=ManagerHttpStatus; bool permit=true; Store store(permit); Dummy aead,rng; SecretBuffer<32> dek; const auto guard=[&](){ return permit; };
	OathRegistryVault<N,2,Store,Dummy,Dummy,decltype(guard)> vault(store,dek,aead,rng,guard); CHECK(vault.provisionEmpty({{1,2,3}})==OwnerLogWrite::Saved);
	ManagerAccess access({true,true,true}); ManagerOwnerSession owner(access); ManagerWriteCoordinator coordinator(access,owner); ManagerSecretLifecycle lifecycle(access,owner);
	std::uint64_t ms=100; auto clock=[&](){ return ms; }; auto now=[&](){ return static_cast<std::uint32_t>(ms); };
	const bool browser=argc==2 && std::strcmp(argv[1],"--browser-service")==0;
	auto calculate=[browser](std::uint8_t hash,const std::uint8_t* bytes,std::size_t size,std::uint64_t counter,unsigned digits,std::uint32_t& code){
		if(browser){ return hotp(static_cast<OtpHash>(hash),bytes,size,counter,digits,code); }
		code=static_cast<std::uint32_t>(counter%1000000); return true;
	};
	using Service=OathManagerService<N,2,Store,Dummy,Dummy,decltype(clock),decltype(calculate)>; Service service(access,owner,coordinator,lifecycle,store,aead,rng,clock,calculate);
	OathManagerHttpRoute<Service,decltype(clock)> http(access,owner,lifecycle,coordinator,service,clock); const ManagerHttpRoute routes[]={http.route()}; ManagerHttpRouter<1> router(access,routes);
	CHECK(access.select(ManagerMode::Basic,true)); ManagerHttpPeer p{1,access.generation(),ManagerTransport::Http,true,1}; std::array<std::uint8_t,2048> out{}; std::size_t written=0;
	auto dispatch=[&](const char* path,const std::uint8_t* data=nullptr,std::size_t size=0,std::size_t cap=2048){ ++p.connection; ManagerHttpRequest r{true,{path,std::strlen(path)},{reinterpret_cast<const char*>(data),size}}; return router.dispatch(r,p,now(),out.data(),cap,written); };
	auto complete=[&](bool delivered=true){ return router.responseComplete(p.connection,delivered,now()); };
	auto get=[&](unsigned n){ std::uint64_t v=0; for(unsigned i=0;i<n;++i){ v|=std::uint64_t(out[i])<<(8*i); } return v; };
	auto put=[](std::uint8_t* data,std::uint64_t v,unsigned n){ for(unsigned i=0;i<n;++i){ data[i]=static_cast<std::uint8_t>(v>>(8*i)); } };
	CHECK(dispatch("/api/v1/oath-list")==S::Denied && !written); complete();
	CHECK(access.select(ManagerMode::Secure,true)); p.generation=access.generation(); p.transport=ManagerTransport::VerifiedHttps;
	const auto login=owner.beginLogin(1,p.transport,now()); CHECK(login && owner.complete(1,login,true,now())); CHECK(dispatch("/api/v1/oath-list")==S::Denied); complete();
	CHECK(lifecycle.unlockManager(1,now,guard,[](auto&){ return true; })); CHECK(dispatch("/api/v1/oath-list")==S::Ok && written==12 && out[5]==0 && out[8]==1 && complete());
	// Test-only transport. A parent Chromium harness submits its own fixed fixtures;
	// authentication hardware and storage are synthetic, but the RFC vector uses Mbed TLS.
	if(browser){
		std::string line;
		while(std::getline(std::cin,line)){
			const auto split=line.find(' '); CHECK(split<48 && line.size()<64);
			const auto path=line.substr(0,split); const auto n=std::stoul(line.substr(split+1));
			SecretBuffer<677> body; CHECK(n<=body.size());
			if(n){ CHECK(std::cin.read(reinterpret_cast<char*>(body.data()),n)); }
			if(path=="finish"){
				CHECK(!n && store.generation==5 && !coordinator.writeActive());
				lifecycle.poll(now()); return 0;
			}
			if(path=="/api/v1/owner-authenticate"){
				// Only the attempt id crosses this fixture boundary. The browser checked a fixed test value.
				CHECK(n==4); std::uint32_t attempt=0;
				for(unsigned i=0;i<4;++i){ attempt|=std::uint32_t(body.data()[i])<<(8*i); }
				const auto lock=coordinator.beginAuthentication(p.channel,p.transport,attempt,now());
				CHECK(lock && owner.complete(p.channel,attempt,true,now()) && coordinator.finishAuthentication(lock,true));
				std::cout<<"0\n"<<std::flush; continue;
			}
			CHECK(path=="/api/v1/oath-list" || path=="/api/v1/oath-prepare" || path=="/api/v1/oath-auth-begin" ||
				path=="/api/v1/oath-commit" || path=="/api/v1/oath-cancel");
			if(path=="/api/v1/oath-prepare"){ ms+=5000; }
			const auto status=dispatch(path.c_str(),n?body.data():nullptr,n);
			body.clear();
			if(status!=S::Ok){ complete(); std::cout<<"-1\n"<<std::flush; continue; }
			CHECK(router.permit(p,now()) && written<=out.size());
			std::cout<<written<<'\n'; if(written){ std::cout.write(reinterpret_cast<const char*>(out.data()),written); }
			std::cout.flush(); CHECK(complete()); out.fill(0);
		}
		return 1;
	}
	CHECK(argc==1);
	std::array<std::uint8_t,8> id{};
	auto prepare=[&](const std::uint8_t* data,std::size_t n){ CHECK(dispatch("/api/v1/oath-prepare",data,n)==S::Ok && written==8 && get(8)); put(id.data(),get(8),8); CHECK(complete()); };
	auto auth=[&](){ CHECK(dispatch("/api/v1/oath-auth-begin",id.data(),8)==S::Ok && written==4); const auto attempt=static_cast<std::uint32_t>(get(4)); CHECK(complete()); const auto lock=coordinator.beginAuthentication(p.channel,p.transport,attempt,now()); CHECK(lock && owner.complete(p.channel,attempt,true,now()) && coordinator.finishAuthentication(lock,true)); };
	auto commit=[&](std::size_t cap=2048){ return dispatch("/api/v1/oath-commit",id.data(),8,cap); };
	SecretBuffer<OathRecordBytes> hot,tot; make(hot,'a',OathKind::Hotp); make(tot,'b',OathKind::Totp); SecretBuffer<5+OathRecordBytes> reg; reg.data()[0]=1; put(reg.data()+1,1,4); std::copy_n(hot.data(),hot.size(),reg.data()+5);
	CHECK(dispatch("/api/v1/oath-prepare",reg.data(),reg.size()-1)==S::Invalid); complete();
	prepare(reg.data(),reg.size()); CHECK(commit()==S::Denied); complete(); CHECK(store.generation==1);
	prepare(reg.data(),reg.size()); auth(); CHECK(commit(16)==S::Invalid && store.generation==1); complete(); CHECK(commit()==S::Ok && written==9 && get(8)==1 && complete());
	CHECK(dispatch("/api/v1/oath-list")==S::Ok && written==31 && out[4]==1 && out[5]==1 && complete());
	tot.data()[4]=2; tot.data()[24]=1; tot.data()[25]=1;
	put(reg.data()+1,2,4); std::copy_n(tot.data(),tot.size(),reg.data()+5); prepare(reg.data(),reg.size()); auth(); CHECK(commit()==S::Ok && get(8)==2 && complete()); reg.clear();
	CHECK(dispatch("/api/v1/oath-list")==S::Ok && written==56 && out[4]==2 && out[5]==2 && out[8]==3 && out[30]==15 && out[31]==0 && out[32]==0 && out[33]=='a' && out[52]==1 && out[53]==1 && out[54]==0 && out[55]=='b' && complete());
	std::array<std::uint8_t,9> read{}; read[0]=4; put(read.data()+1,1,8);
	prepare(read.data(),read.size()); auth(); CHECK(commit()==S::Ok && written==15 && out[8]==6 && std::equal(out.begin()+9,out.begin()+15,"000000") && store.generation==4);
	CHECK(!complete(false)); CHECK(commit()==S::Denied && store.generation==4); complete();
	ms+=5000; prepare(read.data(),read.size()); auth(); CHECK(commit()==S::Ok && std::equal(out.begin()+9,out.begin()+15,"000001") && store.generation==5 && complete());
	std::array<std::uint8_t,13> sync{}; sync[0]=3; put(sync.data()+1,89000,8); put(sync.data()+9,10,4); ms+=5000; prepare(sync.data(),sync.size()); auth(); CHECK(commit()==S::Ok && complete());
	put(read.data()+1,2,8); prepare(read.data(),read.size()); auth(); CHECK(commit()==S::Ok && written==15 && std::equal(out.begin()+9,out.begin()+15,"000002"));
	ms+=1000; CHECK(!router.permit(p,now()) && !complete()); CHECK(store.generation==5);
	// 登録時の追加制限によりコピーは拒否し、保存世代は変化しない。
	ms+=5000; read[0]=5; prepare(read.data(),read.size()); auth(); CHECK(commit()==S::Failed && store.generation==5); complete(); read[0]=4;
	// 未配送の予約は再認証できない。
	CHECK(dispatch("/api/v1/oath-prepare",read.data(),read.size())==S::Ok); put(id.data(),get(8),8); CHECK(!complete(false)); CHECK(dispatch("/api/v1/oath-auth-begin",id.data(),8)==S::Denied); complete();
	// 認可条件変更は明示確認・対象世代・個別再認証を必要とする。
	std::array<std::uint8_t,17> policy{}; policy[0]=10; put(policy.data()+1,5,4); put(policy.data()+5,1,8); policy[13]=15; policy[14]=1; policy[15]=1;
	CHECK(dispatch("/api/v1/oath-prepare",policy.data(),policy.size())==S::Invalid); complete(); policy[16]=1;
	policy[14]=16; CHECK(dispatch("/api/v1/oath-prepare",policy.data(),policy.size())==S::Invalid); complete(); policy[14]=1;
	prepare(policy.data(),policy.size()); CHECK(commit()==S::Denied && store.generation==5); complete();
	put(policy.data()+1,4,4); prepare(policy.data(),policy.size()); auth(); CHECK(commit()==S::Conflict && store.generation==5); complete(); put(policy.data()+1,5,4);
	prepare(policy.data(),policy.size()); auth(); CHECK(commit()==S::Ok && store.generation==6 && written==9 && get(8)==0 && complete());
	CHECK(dispatch("/api/v1/oath-list")==S::Ok && out[30]==15 && out[31]==1 && out[32]==1 && complete());
	// 物理承認なしの旧APIと未承認の新APIではHOTPを消費しない。
	ms+=5000; put(read.data()+1,1,8); read[0]=4; prepare(read.data(),read.size()); auth(); CHECK(commit()==S::Failed && store.generation==6 && !written); complete();
	ms+=5000; read[0]=8; prepare(read.data(),read.size()); auth(); CHECK(commit()==S::Denied && store.generation==6 && !written); complete();
	// 対象予約に新規承認を拘束し、別対象と古い承認を拒否する。
	prepare(read.data(),read.size()); auth(); auto target=coordinator.physicalTarget(now()); CHECK(target.target); auto wrong=target; ++wrong.target;
	CHECK(!coordinator.physicalFor(wrong,1,now()) && coordinator.physicalFor(target,1,now()));
	CHECK(commit()==S::Ok && store.generation==7 && written==15 && std::equal(out.begin()+9,out.begin()+15,"000002") && complete());
	ms+=5000; read[0]=8; prepare(read.data(),read.size()); auth(); target=coordinator.physicalTarget(now()); CHECK(!coordinator.physicalFor(target,1,now()) && coordinator.physicalFor(target,2,now()));
	CHECK(commit()==S::Ok && store.generation==8 && std::equal(out.begin()+9,out.begin()+15,"000003")); lifecycle.lockManager(); CHECK(!router.permit(p,now()) && !complete());
	CHECK(dispatch("/api/v1/oath-list")==S::Denied && !written); complete();
	std::cout<<"OATH manager HTTP PASS\n";
}
