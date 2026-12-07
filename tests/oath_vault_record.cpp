#include <vault_record_store.hpp>
#include <record_output.hpp>
#include <record_hmac.hpp>
#include <manager_vault_mbedtls.hpp>
#include <cstdlib>
#include <cstring>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
constexpr std::size_t SnapshotBytes=1408,Page=256,FrameBytes=1536;
struct Flash {
	std::array<std::array<std::uint8_t,FrameBytes>,2> slots{};
	std::size_t budget=FrameBytes;
	Flash(){ for(auto& s:slots){ s.fill(0xff); } }
	bool read(unsigned s,std::size_t offset,std::uint8_t* out,std::size_t n){ if(s>=2 || offset>FrameBytes || n>FrameBytes-offset){ return false; } std::copy_n(slots[s].data()+offset,n,out); return true; }
	bool erase(unsigned s){ if(s>=2){ return false; } slots[s].fill(0xff); return true; }
	bool program(unsigned s,std::size_t offset,const std::uint8_t* in,std::size_t n){
		if(s>=2 || offset%Page || n!=Page || offset>FrameBytes-Page){ return false; }
		for(std::size_t i=0;i<n;++i){ auto& b=slots[s][offset+i]; if(!budget || (b&in[i])!=in[i]){ return false; } --budget; b&=in[i]; } return true;
	}
};
struct Auth {
	std::array<std::uint8_t,32> key{};
	bool mac(const std::uint8_t* p,std::size_t n,std::uint8_t* out){ const auto* md=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256); return md && mbedtls_md_hmac(md,key.data(),key.size(),p,n,out)==0; }
};
// 独立アンカーの比較交換だけを模擬する。実機の巻戻し耐性を保証するものではない。
struct Anchor {
	OwnerAnchor current{}; bool uncertain=false;
	bool load(OwnerAnchor& out){ out=current; return true; }
	template<class Guard> OwnerAnchorWrite replace(const OwnerAnchor& before,const OwnerAnchor& after,Guard guard){
		if(!(before==current)){ return OwnerAnchorWrite::Conflict; }
		if(!guard()){ return OwnerAnchorWrite::Denied; }
		current=after; if(uncertain){ return OwnerAnchorWrite::Uncertain; } return OwnerAnchorWrite::Saved;
	}
};
struct Rng { unsigned next=1; bool operator()(std::uint8_t* p,std::size_t n){ for(std::size_t i=0;i<n;++i){ p[i]=static_cast<std::uint8_t>(next++); } return true; } };
struct Virgin { bool& value; bool operator()(){ return value; } };
using Log=ManagerOwnerAnchoredLog<SnapshotBytes+61,Page,Flash,Auth,Anchor>;
using Store=VaultAnchoredSnapshotStore<SnapshotBytes,2,Page,Flash,Auth,Anchor,Virgin>;
static_assert(Log::recordBytes()==FrameBytes,"test frame size");
void makeRecord(SecretBuffer<OathRecordBytes>& b,OathKind kind){
	auto* p=b.data(); p[0]='K'; p[1]='C'; p[2]='O'; p[3]='A'; p[4]=1; p[5]=static_cast<std::uint8_t>(kind); p[7]=6; if(kind==OathKind::Totp){ p[8]=30; } p[10]=20; p[14]=1; p[288]='a'; std::memcpy(p+544,"12345678901234567890",20);
}
void testStore(){
	Flash flash; Auth auth; auth.key.fill(0x42); Anchor anchor; Rng rng; VaultMbedTlsAead aead; bool virgin=true,permit=true;
	SecretBuffer<32> dek,wrong; std::memset(dek.data(),0x11,32); std::memset(wrong.data(),0x22,32);
	SecretBuffer<OathRecordBytes> hot,tot; makeRecord(hot,OathKind::Hotp); makeRecord(tot,OathKind::Totp);
	std::array<std::uint8_t,16> vault{}; vault.fill(7); const std::array<VaultSnapshotSpec,2> specs{{{7,OathRecordBytes},{8,OathRecordBytes}}};
	Log log(flash,auth,anchor); Store store(log,{virgin},specs,vault,20); const auto guard=[&](){ return permit; };
	const Store::Records initial{{{7,hot.data(),hot.size()},{8,tot.data(),tot.size()}}};
	CHECK(store.provision(dek,initial,aead,rng,guard)==OwnerLogWrite::Saved); virgin=false;
	using Adapter=OathVaultRecordStore<SnapshotBytes,Store,VaultMbedTlsAead,Rng,decltype(guard)>;
	Adapter adapter(store,dek,aead,rng,guard); OathRecordOutput output; OathClock clock; std::uint32_t code=99; unsigned digits=0;
	auto grant=[](std::uint64_t,OathOutput,OathEvidence& e){ e={true,true,true,true,false}; return true; };
	auto live=[&](std::uint64_t,OathOutput){ return permit; };
	auto get=[&](std::uint64_t id,std::uint64_t now){ return output.get(adapter,clock,id,OathOutput::Display,{true,true},now,grant,live,OathRecordHmac{},code,digits); };
	CHECK(!adapter.advance(7,1,0,1)); CHECK(!adapter.withRecord(0,[](auto,auto,auto){ return true; }));
	{ Adapter bad(store,wrong,aead,rng,guard); CHECK(!bad.withRecord(7,[](auto,auto,auto){ return true; })); }
	flash.budget=FrameBytes; CHECK(get(7,0) && code==755224 && digits==6 && anchor.current.revision==2);
	const auto saved=flash; const auto current=anchor.current;
	flash.budget=Page; CHECK(!get(7,5000) && code==755224 && anchor.current==current);
	flash.budget=FrameBytes; CHECK(get(7,10000) && code==287082 && anchor.current.revision==3);
	CHECK(clock.synchronize(15000,59000,0,true,true)); const auto before=anchor.current; CHECK(get(8,15000) && code==287082 && anchor.current==before);
	CHECK(adapter.withRecord(7,[&](const std::uint8_t* p,std::size_t n,std::uint64_t gen){ OathRecordView v; CHECK(viewOathRecord(p,n,v,true) && v.counter==2); CHECK(!adapter.advance(7,gen,1,2)); CHECK(!adapter.advance(7,gen,2,3)); return true; }));
	CHECK(adapter.withRecord(8,[&](const std::uint8_t* p,std::size_t n,std::uint64_t){ return n==tot.size() && std::memcmp(p,tot.data(),n)==0; }));
	permit=false; CHECK(!get(7,20000)); permit=true;
	flash.budget=FrameBytes; anchor.uncertain=true; CHECK(!get(7,20000) && anchor.current.revision==4 && code==287082);
	CHECK(!adapter.withRecord(7,[](auto,auto,auto){ return true; }));
	anchor.uncertain=false; Log reboot(flash,auth,anchor); Store restored(reboot,{virgin},specs,vault,20); Adapter after(restored,dek,aead,rng,guard);
	CHECK(after.withRecord(7,[](const std::uint8_t* p,std::size_t n,std::uint64_t){ OathRecordView v; return viewOathRecord(p,n,v,true) && v.counter==3; }));
	auto oldFlash=saved; Log rolled(oldFlash,auth,anchor); Store rolledStore(rolled,{virgin},specs,vault,20); Adapter rolledAdapter(rolledStore,dek,aead,rng,guard); CHECK(!rolledAdapter.withRecord(7,[](auto,auto,auto){ return true; }));
	const auto* seed=hot.data()+544; for(const auto& slot:flash.slots){ CHECK(std::search(slot.begin(),slot.end(),seed,seed+20)==slot.end()); }
}
int main(){ testStore(); std::cout<<"OATH encrypted vault PASS\n"; }
