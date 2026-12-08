#include <registry_vault.hpp>
#include <bound_registry_records.hpp>
#include <manager_vault_snapshot.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
constexpr std::size_t N=1536;
struct Dummy {};
// 実スナップショットCodecと保存結果の模擬。暗号・Flash・アンカーの試験ではない。
struct Store {
	using Format=VaultSnapshot<N,4>; using Records=Format::Records;
	Format format{{{{1,32},{2,OathRecordBytes},{3,OathRecordBytes},{4,OathBindingImage<4>::Bytes}}}};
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
	using Registry=OathBoundRegistryRecords<2,4>; using Vault=OathRegistryVault<N,2,Store,Dummy,Dummy,decltype(guard),Registry>;
	const Registry registry({0x53533434u,5,44,0x3fffffu&~((1u<<18)|(1u<<20)|(1u<<21))});
	Vault vault(store,dek,aead,rng,guard,registry); OathKeyBindings<4> map; std::uint32_t generation=0; std::uint64_t id=0;
	SecretBuffer<OathRecordBytes> a,b; make(a,'a',OathKind::Hotp); make(b,'b',OathKind::Totp);
	CHECK(!vault.readBindings(map,generation)); CHECK(vault.provisionEmpty({{1,2,3,4}})==OwnerLogWrite::Saved);
	CHECK(vault.insert(1,a,id)==OwnerLogWrite::Saved && id==1); CHECK(vault.insert(2,b,id)==OwnerLogWrite::Saved && id==2);
	CHECK(vault.setBinding(2,0,3,1)==OwnerLogWrite::Conflict); CHECK(vault.setBinding(3,0,18,1)==OwnerLogWrite::Failed); CHECK(vault.setBinding(3,0,22,1)==OwnerLogWrite::Failed); CHECK(vault.setBinding(3,0,3,99)==OwnerLogWrite::Failed);
	CHECK(vault.setBinding(3,0,3,1)==OwnerLogWrite::Saved); CHECK(vault.setBinding(4,1,4,1)==OwnerLogWrite::Saved); CHECK(vault.setBinding(5,0,5,2)==OwnerLogWrite::Saved);
	CHECK(!map.lookup(0,3)); CHECK(vault.readBindings(map,generation) && generation==6 && map.lookup(0,3)==1 && map.lookup(1,4)==1 && map.lookup(0,5)==2);
	CHECK(vault.withRecord(1,[&](const std::uint8_t*,std::size_t,std::uint64_t g){ return vault.advance(1,g,0,1); }));
	CHECK(vault.readBindings(map,generation) && generation==7 && map.lookup(0,3)==1);
	store.result=OwnerLogWrite::Failed; CHECK(vault.erase(7,1)==OwnerLogWrite::Failed && store.generation==7); CHECK(vault.readBindings(map,generation) && map.lookup(0,3)==1);
	store.result=OwnerLogWrite::Uncertain; CHECK(vault.erase(7,1)==OwnerLogWrite::Uncertain && store.generation==8); CHECK(!vault.readBindings(map,generation) && !generation && map.lookup(0,3)==1);
	store.fault=false; store.result=OwnerLogWrite::Saved; Vault reboot(store,dek,aead,rng,guard,registry);
	CHECK(reboot.readBindings(map,generation) && generation==8 && !map.lookup(0,3) && !map.lookup(1,4) && map.lookup(0,5)==2);
	CHECK(reboot.insert(8,a,id)==OwnerLogWrite::Saved && id==3); CHECK(reboot.setBinding(9,0,3,1)==OwnerLogWrite::Failed); CHECK(reboot.setBinding(9,0,3,3)==OwnerLogWrite::Saved);
	store.revoke=true; CHECK(reboot.setBinding(10,0,5,0)==OwnerLogWrite::Uncertain && !permit); CHECK(!reboot.readBindings(map,generation) && !generation);
	permit=true; store.revoke=false; CHECK(reboot.readBindings(map,generation) && generation==11 && map.lookup(0,3)==3 && !map.lookup(0,5));
	// 正常な外側画像でも、存在しないIDを含むKCOBを拒否する。
	Store::Records records; CHECK(store.format.decode(records,store.image)); OathBindingImage<4>::Image bad{}; std::copy_n(records[3].data,bad.size(),bad.data()); bad[18]=99; records[3].data=bad.data(); CHECK(store.format.encode(store.image,records));
	CHECK(!reboot.readBindings(map,generation) && !generation); CHECK(!reboot.withRecord(3,[](auto,auto,auto){ return true; })); CHECK(reboot.setBinding(11,0,3,0)==OwnerLogWrite::Failed);
	std::cout<<"OATH bound registry PASS\n";
}
