#include <registry_vault.hpp>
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
	using Vault=OathRegistryVault<N,2,Store,Dummy,Dummy,decltype(guard)>; Vault vault(store,dek,aead,rng,guard);
	Vault::Entries list{}; std::uint32_t gen=99; std::uint64_t id=99; SecretBuffer<OathRecordBytes> a,b,c; make(a,'a',OathKind::Hotp); make(b,'b',OathKind::Totp); make(c,'c',OathKind::Hotp);
	CHECK(!vault.list(list,gen) && gen==0); CHECK(vault.provisionEmpty({{1,2,3}})==OwnerLogWrite::Saved); CHECK(vault.provisionEmpty({{1,2,3}})==OwnerLogWrite::Conflict);
	CHECK(vault.list(list,gen) && gen==1 && !list[0].id); CHECK(vault.insert(0,a,id)==OwnerLogWrite::Conflict && id==99);
	CHECK(vault.insert(1,a,id)==OwnerLogWrite::Saved && id==1); CHECK(vault.insert(2,a,id)==OwnerLogWrite::Failed); CHECK(vault.insert(2,b,id)==OwnerLogWrite::Saved && id==2);
	CHECK(vault.list(list,gen) && gen==3 && list[0].id==1 && list[1].metadata.account[0]=='b');
	CHECK(vault.erase(2,1)==OwnerLogWrite::Conflict); CHECK(vault.erase(3,1)==OwnerLogWrite::Saved); CHECK(vault.insert(4,c,id)==OwnerLogWrite::Saved && id==3);
	CHECK(!vault.withRecord(1,[](auto,auto,auto){ return true; })); CHECK(!vault.advance(3,5,0,1));
	CHECK(vault.withRecord(3,[&](const std::uint8_t* p,std::size_t n,std::uint64_t g){ OathRecordView v; CHECK(viewOathRecord(p,n,v,true) && v.counter==0); CHECK(vault.erase(5,2)==OwnerLogWrite::Denied); CHECK(vault.advance(3,g,0,1)); CHECK(!vault.advance(3,g,1,2)); return true; }));
	CHECK(vault.withRecord(3,[](const std::uint8_t* p,std::size_t n,std::uint64_t g){ OathRecordView v; return g==6 && viewOathRecord(p,n,v,true) && v.counter==1; }));
	store.result=OwnerLogWrite::Failed; CHECK(vault.erase(6,2)==OwnerLogWrite::Failed && store.generation==6);
	store.result=OwnerLogWrite::Uncertain; CHECK(vault.erase(6,2)==OwnerLogWrite::Uncertain && store.generation==7); CHECK(!vault.list(list,gen) && !gen && !list[0].id);
	store.fault=false; store.result=OwnerLogWrite::Saved; Vault reboot(store,dek,aead,rng,guard); CHECK(reboot.list(list,gen) && gen==7 && list[0].id==3 && !list[1].id);
	store.revoke=true; CHECK(reboot.insert(7,b,id)==OwnerLogWrite::Uncertain && id==3 && !permit); CHECK(!reboot.list(list,gen) && !gen); permit=true; store.revoke=false;
	CHECK(reboot.list(list,gen) && gen==8 && list[1].id==4);
	// 既存項目の認可変更ではID・シード・カウンターを維持し、旧世代・不正マスク・削除IDは拒否する。
	const OathRecordPolicy policy{5,1,4};
	CHECK(reboot.changePolicy(7,3,policy)==OwnerLogWrite::Conflict && reboot.changePolicy(8,1,policy)==OwnerLogWrite::Conflict);
	CHECK(reboot.changePolicy(8,3,{1,2,0})==OwnerLogWrite::Failed && store.generation==8);
	store.result=OwnerLogWrite::Failed; CHECK(reboot.changePolicy(8,3,policy)==OwnerLogWrite::Failed && store.generation==8);
	store.result=OwnerLogWrite::Saved; CHECK(reboot.changePolicy(8,3,policy)==OwnerLogWrite::Saved && store.generation==9);
	CHECK(reboot.changePolicy(9,3,policy)==OwnerLogWrite::Saved && store.generation==9);
	CHECK(reboot.withRecord(3,[](const std::uint8_t* p,std::size_t n,std::uint64_t g){ OathRecordView v; return g==9 && viewOathRecord(p,n,v,true) && v.counter==1 && v.seedSize==20 && v.seed[0]==1 && v.account[0]=='c' && v.policy.enabled==5 && v.policy.fresh==1 && v.policy.physical==4; }));
	store.result=OwnerLogWrite::Uncertain; CHECK(reboot.changePolicy(9,3,{15,0,0})==OwnerLogWrite::Uncertain && store.generation==10 && !reboot.list(list,gen));
	std::cout<<"OATH registry vault PASS\n";
}
