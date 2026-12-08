#include "../keycore/auth/secret/manager_owner_anchored_log.hpp"
#include "../keycore/auth/transport/manager_client_registry_store.hpp"
#ifdef KEYCORE_VAULT_TEST_MBEDTLS
#include <mbedtls/md.h>
#else
#include <openssl/hmac.h>
#endif
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
struct Auth {
	std::array<unsigned char,32> key{};
#ifdef KEYCORE_VAULT_TEST_MBEDTLS
	bool mac(const std::uint8_t* p,std::size_t n,std::uint8_t* out){ const auto* md=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256); return md && mbedtls_md_hmac(md,key.data(),key.size(),p,n,out)==0; }
#else
	bool mac(const std::uint8_t* p,std::size_t n,std::uint8_t* out){ unsigned len=0; return HMAC(EVP_sha256(),key.data(),static_cast<int>(key.size()),p,n,out,&len) && len==32; }
#endif
};
struct Flash {
	std::array<std::array<std::uint8_t,512>,2> bytes;
	std::size_t budget=1024; bool eraseFail=false;
	int readFaultSlot=-1; std::size_t readFaultOffset=512; bool readFaultCorrupt=false;
	Flash(){ for(auto& b:bytes){ b.fill(0xff); } }
	bool read(unsigned slot,std::size_t off,std::uint8_t* out,std::size_t n){ if(slot>=2 || off+n>512 || n!=256 || off%256){ return false; } std::copy_n(bytes[slot].data()+off,n,out); if(static_cast<int>(slot)==readFaultSlot && readFaultOffset>=off && readFaultOffset-off<n){ if(!readFaultCorrupt){ return false; } out[readFaultOffset-off]^=1; } return true; }
	bool erase(unsigned slot){ if(slot>=2){ return false; } if(eraseFail){ bytes[slot][0]=0xff; return false; } bytes[slot].fill(0xff); return true; }
	bool program(unsigned slot,std::size_t off,const std::uint8_t* p,std::size_t n){
		if(slot>=2 || off+n>512 || n!=256 || off%256){ return false; }
		for(std::size_t i=0;i<n;++i){ if(!budget || (bytes[slot][off+i]&p[i])!=p[i]){ return false; } --budget; bytes[slot][off+i]&=p[i]; } return true;
	}
};
struct Anchor {
	OwnerAnchor current{}; OwnerAnchorWrite result=OwnerAnchorWrite::Saved; bool readable=true, uncertainSaved=false;
	bool load(OwnerAnchor& out){ if(!readable){ return false; } out=current; return true; }
	template<class Guard> OwnerAnchorWrite replace(const OwnerAnchor& before,const OwnerAnchor& after,Guard guard){
		if(!(before==current)){ return OwnerAnchorWrite::Conflict; }
		if(!guard()){ return OwnerAnchorWrite::Denied; }
		if(result==OwnerAnchorWrite::Saved || (result==OwnerAnchorWrite::Uncertain && uncertainSaved)){ current=after; }
		return result;
	}
};
// 登録の失効を実MAC・既存二重領域ログへ接続する。Flashと独立アンカーは模擬とする。
using S=OwnerLogState; using W=OwnerLogWrite;
void testClientRegistry(){
	using Registry=ManagerClientRegistry<2>; using Kind=ManagerClientResource;
	using ClientLog=ManagerOwnerAnchoredLog<Registry::Image{}.size(),256,Flash,Auth,Anchor>;
	Auth auth; auth.key.fill(0x42); Flash flash; Anchor anchor; ClientLog log(flash,auth,anchor);
	ManagerClientRegistryStore<2,ClientLog> store(log); ManagerClientFingerprint fingerprint{}; fingerprint[0]=1; auto yes=[](){ return true; };
	CHECK(log.append(nullptr,Registry::initial(),yes)==W::Saved); CHECK(store.add(fingerprint,Kind::OtpCode,7,yes)==W::Saved);
	const auto baseline=flash; const auto saved=anchor; Registry::Image out{}; ManagerClientScope scope;
	for(std::size_t cut=0;cut<=ClientLog::recordBytes();++cut){
		Flash f=baseline; Anchor h=saved; f.budget=cut; ClientLog writer(f,auth,h); ManagerClientRegistryStore<2,ClientLog> change(writer);
		const auto result=change.revoke(1,yes); ClientLog reboot(f,auth,h); ManagerClientRegistryStore<2,ClientLog> restored(reboot);
		CHECK(restored.load(out)); CHECK(Registry::find(out,fingerprint,scope)==(cut<ClientLog::recordBytes())); CHECK(result==(cut<ClientLog::recordBytes()?W::Failed:W::Saved));
	}
	CHECK(store.revoke(1,yes)==W::Saved && store.load(out) && !Registry::find(out,fingerprint,scope));
	Flash old=baseline; ClientLog rollback(old,auth,anchor); ManagerClientRegistryStore<2,ClientLog> rejected(rollback); CHECK(!rejected.load(out));
	flash.budget=512; CHECK(store.add(fingerprint,Kind::OtpCode,7,yes)==W::Saved && store.load(out) && Registry::find(out,fingerprint,scope) && scope.client==2);
	flash.budget=512; anchor.result=OwnerAnchorWrite::Uncertain; anchor.uncertainSaved=true; CHECK(store.revoke(2,yes)==W::Uncertain && !store.load(out));
	ClientLog reboot(flash,auth,anchor); ManagerClientRegistryStore<2,ClientLog> restored(reboot); CHECK(restored.load(out) && !Registry::find(out,fingerprint,scope));
}
int main(){ testClientRegistry(); std::cout<<"manager client anchored registry PASS\n"; }
