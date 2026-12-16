#include "recovery_device_id_store.hpp"
#ifdef KEYCORE_VAULT_TEST_MBEDTLS
#include <mbedtls/md.h>
#else
#include <openssl/hmac.h>
#endif
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
namespace {
struct Auth {
	std::array<unsigned char,32> key{};
#ifdef KEYCORE_VAULT_TEST_MBEDTLS
	bool mac(const std::uint8_t* p,std::size_t n,std::uint8_t* out){ const auto* md=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256); return md && mbedtls_md_hmac(md,key.data(),key.size(),p,n,out)==0; }
#else
	bool mac(const std::uint8_t* p,std::size_t n,std::uint8_t* out){ unsigned len=0; return HMAC(EVP_sha256(),key.data(),static_cast<int>(key.size()),p,n,out,&len) && len==32; }
#endif
};
struct Flash {
	std::array<std::array<std::uint8_t,256>,2> bytes;
	unsigned budget=256; bool readable=true;
	Flash(){ for(auto& b:bytes){ b.fill(0xff); } }
	bool read(unsigned slot,std::size_t off,std::uint8_t* out,std::size_t n){ if(!readable || slot>=2 || off!=0 || n!=256){ return false; } std::copy_n(bytes[slot].data(),n,out); return true; }
	bool erase(unsigned slot){ if(slot>=2){ return false; } bytes[slot].fill(0xff); return true; }
	bool program(unsigned slot,std::size_t off,const std::uint8_t* p,std::size_t n){
		if(slot>=2 || off!=0 || n!=256){ return false; }
		for(std::size_t i=0;i<n;++i){ if(!budget || (bytes[slot][i]&p[i])!=p[i]){ return false; } --budget; bytes[slot][i]&=p[i]; } return true;
	}
};
struct Anchor {
	OwnerAnchor current{}; OwnerAnchorWrite result=OwnerAnchorWrite::Saved; bool readable=true,uncertainSaved=false;
	bool load(OwnerAnchor& out){ if(!readable){ return false; } out=current; return true; }
	template<class Guard> OwnerAnchorWrite replace(const OwnerAnchor& before,const OwnerAnchor& after,Guard guard){
		if(!(before==current)){ return OwnerAnchorWrite::Conflict; }
		if(!guard()){ return OwnerAnchorWrite::Denied; }
		if(result==OwnerAnchorWrite::Saved || (result==OwnerAnchorWrite::Uncertain && uncertainSaved)){ current=after; }
		return result;
	}
};
struct Virgin { const bool* allowed; bool operator()() const{ return *allowed; } };
using Log=ManagerOwnerAnchoredLog<20,256,Flash,Auth,Anchor>;
using Store=RecoveryDeviceIdAnchoredStore<256,Flash,Auth,Anchor,Virgin>;
using S=RecoveryDeviceIdState;
const auto yes=[](){ return true; };
const auto rng=[](std::uint8_t* p,std::size_t n){ for(std::size_t i=0;i<n;++i){ p[i]=static_cast<std::uint8_t>(i+1); } return true; };
void testStore(){
	Auth auth; auth.key.fill(0x42); Flash f; Anchor a; bool virgin=true; Log log(f,auth,a); Store store(log,{&virgin}); RecoveryDeviceId id,loaded;
	CHECK(store.read(id)==S::Virgin && !id.valid());
	CHECK(initializeRecoveryDeviceId(id,store,rng,yes) && id.valid() && a.current.revision==1);
	virgin=false; CHECK(loadRecoveryDeviceId(loaded,store,yes) && loaded==id);
	CHECK(!initializeRecoveryDeviceId(loaded,store,rng,yes) && !loaded.valid());
	CHECK(!store.writeInitial(id,yes) && a.current.revision==1);
	Log reboot(f,auth,a); Store restored(reboot,{&virgin}); CHECK(loadRecoveryDeviceId(loaded,restored,yes) && loaded==id);
	// 一度初期化した記録の消失を未初期化として扱わない。
	{ Flash empty; Log missing(empty,auth,a); Store s(missing,{&virgin}); CHECK(s.read(loaded)==S::Invalid && !loaded.valid()); }
	{ Anchor empty; Log missing(f,auth,empty); Store s(missing,{&virgin}); CHECK(s.read(loaded)==S::Invalid && !loaded.valid()); virgin=true; CHECK(s.read(loaded)==S::Invalid && !s.writeInitial(id,yes)); virgin=false; }
	{ Auth wrong; Log invalid(f,wrong,a); Store s(invalid,{&virgin}); CHECK(s.read(loaded)==S::Invalid && !loaded.valid()); }
	{ Anchor missing=a; missing.readable=false; Log invalid(f,auth,missing); Store s(invalid,{&virgin}); CHECK(s.read(loaded)==S::Invalid); }
	{ Flash corrupt=f; corrupt.bytes[0][8]^=1; Log invalid(corrupt,auth,a); Store s(invalid,{&virgin}); CHECK(s.read(loaded)==S::Invalid); }
	virgin=true; a.current={}; CHECK(store.read(loaded)==S::Invalid && !loaded.valid() && !store.writeInitial(id,yes));
}
void testInitialFailures(){
	Auth auth; auth.key.fill(0x52); bool virgin=true; RecoveryDeviceId out;
	// 全プログラム位置の中断を模擬し、確定していないIDを返さない。
	for(unsigned cut=0;cut<=256;++cut){ Flash f; Anchor a; f.budget=cut; Log log(f,auth,a); Store store(log,{&virgin}); const bool ok=initializeRecoveryDeviceId(out,store,rng,yes); CHECK(ok==(cut==256) && out.valid()==ok); Log reboot(f,auth,a); Store restored(reboot,{&virgin}); CHECK(restored.read(out)==(ok?S::Ready:S::Virgin)); }
	for(unsigned stop=1;stop<=12;++stop){ Flash f; Anchor a; Log log(f,auth,a); Store store(log,{&virgin}); unsigned calls=0; auto guard=[&](){ return ++calls<stop; }; const bool ok=initializeRecoveryDeviceId(out,store,rng,guard); CHECK(out.valid()==ok); if(!ok){ CHECK(!out.valid()); } if(a.current.revision){ Log reboot(f,auth,a); Store restored(reboot,{&virgin}); CHECK(loadRecoveryDeviceId(out,restored,yes)); } }
	for(bool committed:{false,true}){ Flash f; Anchor a; a.result=OwnerAnchorWrite::Uncertain; a.uncertainSaved=committed; Log log(f,auth,a); Store store(log,{&virgin}); CHECK(!initializeRecoveryDeviceId(out,store,rng,yes) && store.faulted() && !out.valid()); CHECK(store.read(out)==S::Invalid && !initializeRecoveryDeviceId(out,store,rng,yes)); Log reboot(f,auth,a); Store restored(reboot,{&virgin}); CHECK(restored.read(out)==(committed?S::Ready:S::Virgin)); }
	// MACが正しくても形式不正・全ゼロの保存値を受理しない。
	for(bool magic:{false,true}){ Flash f; Anchor a; Log log(f,auth,a); Log::Payload image{}; if(magic){ image[0]='K'; image[1]='C'; image[2]='D'; image[3]=1; } CHECK(log.append(nullptr,image,yes)==OwnerLogWrite::Saved); Store store(log,{&virgin}); CHECK(store.read(out)==S::Invalid && store.faulted() && !initializeRecoveryDeviceId(out,store,rng,yes)); }
}
}
int main(){ testStore(); testInitialFailures(); std::cout<<"Recovery device anchored store PASS\n"; }
