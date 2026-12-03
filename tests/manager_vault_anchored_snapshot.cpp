#include <manager_vault_anchored_snapshot.hpp>
#ifndef KEYCORE_VAULT_TEST_MBEDTLS
#include <openssl/hmac.h>
#endif
#ifdef KEYCORE_VAULT_TEST_MBEDTLS
#include <manager_vault_mbedtls.hpp>
#include <mbedtls/md.h>
#else
#include <openssl/evp.h>
#endif
#include <cstdlib>
#include <cstring>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
#ifdef KEYCORE_VAULT_TEST_MBEDTLS
using Aead=VaultMbedTlsAead;
#else
// 独立したホスト用AES-GCM実装。
class Aead {
	struct Context { EVP_CIPHER_CTX* ctx=EVP_CIPHER_CTX_new(); ~Context(){ EVP_CIPHER_CTX_free(ctx); } };
public:
	bool seal(const std::uint8_t* key,const std::uint8_t* nonce,const std::uint8_t* aad,std::size_t size,const std::uint8_t* in,std::size_t length,std::uint8_t* out,std::uint8_t* tag){
		Context c; int n=0,m=0; std::uint8_t tail[16]{};
		return c.ctx && EVP_EncryptInit_ex(c.ctx,EVP_aes_256_gcm(),nullptr,key,nonce)==1 && EVP_EncryptUpdate(c.ctx,nullptr,&n,aad,static_cast<int>(size))==1 && EVP_EncryptUpdate(c.ctx,out,&n,in,static_cast<int>(length))==1 && n==static_cast<int>(length) && EVP_EncryptFinal_ex(c.ctx,tail,&m)==1 && m==0 && EVP_CIPHER_CTX_ctrl(c.ctx,EVP_CTRL_GCM_GET_TAG,16,tag)==1;
	}
	bool open(const std::uint8_t* key,const std::uint8_t* nonce,const std::uint8_t* aad,std::size_t size,const std::uint8_t* in,std::size_t length,const std::uint8_t* tag,std::uint8_t* out){
		Context c; int n=0,m=0; SecretBuffer<16> tail;
		return c.ctx && EVP_DecryptInit_ex(c.ctx,EVP_aes_256_gcm(),nullptr,key,nonce)==1 && EVP_DecryptUpdate(c.ctx,nullptr,&n,aad,static_cast<int>(size))==1 && EVP_DecryptUpdate(c.ctx,out,&n,in,static_cast<int>(length))==1 && n==static_cast<int>(length) && EVP_CIPHER_CTX_ctrl(c.ctx,EVP_CTRL_GCM_SET_TAG,16,const_cast<std::uint8_t*>(tag))==1 && EVP_DecryptFinal_ex(c.ctx,tail.data(),&m)==1 && m==0;
	}
};
#endif
struct Rng { unsigned next=1; bool operator()(std::uint8_t* out,std::size_t n){ for(std::size_t i=0;i<n;++i){ out[i]=static_cast<std::uint8_t>(next++); } return true; } };
template<std::size_t N> void fill(SecretBuffer<N>& b,std::uint8_t v){ std::memset(b.data(),v,N); }
template<std::size_t N> bool zero(const SecretBuffer<N>& b){ return std::all_of(b.data(),b.data()+N,[](std::uint8_t v){ return v==0; }); }
struct Auth {
	std::array<std::uint8_t,32> key{};
#ifdef KEYCORE_VAULT_TEST_MBEDTLS
	bool mac(const std::uint8_t* p,std::size_t n,std::uint8_t* out){ const auto* md=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256); return md && mbedtls_md_hmac(md,key.data(),key.size(),p,n,out)==0; }
#else
	bool mac(const std::uint8_t* p,std::size_t n,std::uint8_t* out){ unsigned len=0; return HMAC(EVP_sha256(),key.data(),static_cast<int>(key.size()),p,n,out,&len) && len==32; }
#endif
};
struct Flash {
	std::array<std::array<std::uint8_t,256>,2> slots;
	std::size_t budget=256;
	Flash(){ for(auto& s:slots){ s.fill(0xff); } }
	bool read(unsigned slot,std::size_t off,std::uint8_t* out,std::size_t n){ if(slot>=2 || off || n!=256){ return false; } std::copy_n(slots[slot].data(),n,out); return true; }
	bool erase(unsigned slot){ if(slot>=2){ return false; } slots[slot].fill(0xff); return true; }
	bool program(unsigned slot,std::size_t off,const std::uint8_t* p,std::size_t n){
		if(slot>=2 || off || n!=256){ return false; }
		for(std::size_t i=0;i<n;++i){ if(!budget || (slots[slot][i]&p[i])!=p[i]){ return false; } --budget; slots[slot][i]&=p[i]; } return true;
	}
};
struct Anchor {
	OwnerAnchor current{}; OwnerAnchorWrite result=OwnerAnchorWrite::Saved; bool uncertainSaved=false, readable=true;
	bool load(OwnerAnchor& out){ if(!readable){ return false; } out=current; return true; }
	template<class Guard> OwnerAnchorWrite replace(const OwnerAnchor& before,const OwnerAnchor& after,Guard guard){
		if(!(before==current)){ return OwnerAnchorWrite::Conflict; }
		if(!guard()){ return OwnerAnchorWrite::Denied; }
		if(result==OwnerAnchorWrite::Saved || (result==OwnerAnchorWrite::Uncertain && uncertainSaved)){ current=after; }
		return result;
	}
};
using Log=ManagerOwnerAnchoredLog<93,256,Flash,Auth,Anchor>;
struct Virgin { bool& value; bool operator()(){ return value; } };
using Store=VaultAnchoredSnapshotStore<32,2,256,Flash,Auth,Anchor,Virgin>;
using W=OwnerLogWrite;
void testStore(){
	const std::array<VaultSnapshotSpec,2> specs{{{1,3},{4,4}}}; std::array<std::uint8_t,16> vault; vault.fill(7);
	const std::uint8_t a[]={1,2,3}, b[]={4,5,6,7}, c[]={8,9}, d[]={10};
	const Store::Records first{{{1,a,sizeof(a)},{4,b,sizeof(b)}}}, second{{{1,c,sizeof(c)},{4,d,sizeof(d)}}};
	SecretBuffer<32> dek,out,wrong; fill(dek,0x11); fill(wrong,0x33); Aead aead; Rng rng; Auth auth; auth.key.fill(0x42);
	Flash flash; Anchor anchor; bool virgin=false; Log log(flash,auth,anchor); Store store(log,{virgin},specs,vault,20);
	auto yes=[](){ return true; }; auto no=[](){ return false; }; std::uint32_t generation=99; Store::Records views{};
	CHECK(Log::recordBytes()==256);
	CHECK(!store.load(out,generation,dek,aead,yes) && !generation && zero(out));
	CHECK(store.provision(dek,first,aead,rng,yes)==W::Denied && anchor.current.revision==0);
	virgin=true; CHECK(store.provision(dek,first,aead,rng,no)==W::Denied);
	CHECK(store.provision(dek,first,aead,rng,yes)==W::Saved); virgin=false;
	CHECK(store.load(out,generation,dek,aead,yes) && generation==1 && store.decode(views,out) && views[0].size==3 && views[1].size==4);
	CHECK(!store.load(out,generation,wrong,aead,yes) && !generation && zero(out));
	unsigned calls=0; CHECK(!store.load(out,generation,dek,aead,[&](){ return ++calls==1; }) && zero(out));
	CHECK(store.replace(2,dek,second,aead,rng,yes)==W::Conflict);
	CHECK(store.replace(0xffffffffu,dek,second,aead,rng,yes)==W::Failed);
	CHECK(store.replace(1,wrong,second,aead,rng,yes)==W::Failed);
	auto bad=second; bad[1].id=1; CHECK(store.replace(1,dek,bad,aead,rng,yes)==W::Failed);
	const auto baseline=flash; const auto saved=anchor;
	CHECK(store.provision(dek,second,aead,rng,yes)==W::Denied && flash.slots==baseline.slots);
	// すべてのページ書込み中断位置で、アンカー確定前は旧世代を復元する。
	for(std::size_t cut=0;cut<=256;++cut){
		auto f=baseline; auto h=saved; f.budget=cut; Log writer(f,auth,h); Store s(writer,{virgin},specs,vault,20);
		const auto result=s.replace(1,dek,second,aead,rng,yes); Log reboot(f,auth,h); Store restored(reboot,{virgin},specs,vault,20);
		CHECK(restored.load(out,generation,dek,aead,yes) && restored.decode(views,out));
		if(cut==256){ CHECK(result==W::Saved && generation==2 && views[0].size==2 && views[1].size==1 && !std::memcmp(views[0].data,c,2) && !std::memcmp(views[1].data,d,1)); }
		else { CHECK(result==W::Failed && generation==1 && h.current==saved.current && views[0].size==3 && views[1].size==4 && !std::memcmp(views[0].data,a,3) && !std::memcmp(views[1].data,b,4)); }
	}
	for(unsigned fail=1;fail<=6;++fail){ auto f=baseline; auto h=saved; f.budget=256; Log writer(f,auth,h); Store s(writer,{virgin},specs,vault,20); calls=0; CHECK(s.replace(1,dek,second,aead,rng,[&](){ return ++calls!=fail; })==W::Denied); CHECK(s.load(out,generation,dek,aead,yes) && generation==1); }
	for(bool committed:{false,true}){
		auto f=baseline; auto h=saved; f.budget=256; h.result=OwnerAnchorWrite::Uncertain; h.uncertainSaved=committed; Log writer(f,auth,h); Store s(writer,{virgin},specs,vault,20);
		CHECK(s.replace(1,dek,second,aead,rng,yes)==W::Uncertain);
		CHECK(!s.load(out,generation,dek,aead,yes) && zero(out) && !generation);
		CHECK(s.replace(1,dek,second,aead,rng,yes)==W::Uncertain);
		Log reboot(f,auth,h); Store restored(reboot,{virgin},specs,vault,20);
		CHECK(restored.load(out,generation,dek,aead,yes) && generation==(committed?2u:1u));
	}
	flash.budget=256; CHECK(store.replace(1,dek,second,aead,rng,yes)==W::Saved && store.load(out,generation,dek,aead,yes) && generation==2);
	{ auto f=baseline; Log reboot(f,auth,anchor); Store restored(reboot,{virgin},specs,vault,20); CHECK(!restored.load(out,generation,dek,aead,yes) && zero(out)); }
	{ auto v=vault; ++v[0]; Store wrongVault(log,{virgin},specs,v,20); CHECK(!wrongVault.load(out,generation,dek,aead,yes)); }
	{ Store wrongRecord(log,{virgin},specs,vault,21); CHECK(!wrongRecord.load(out,generation,dek,aead,yes)); }
	{ const std::array<VaultSnapshotSpec,2> other{{{1,3},{5,4}}}; Store wrongSchema(log,{virgin},other,vault,20); CHECK(!wrongSchema.load(out,generation,dek,aead,yes)); }
	for(std::size_t i=0;i<256;++i){ auto f=flash; auto h=anchor; f.slots[1][i]^=1; Log reboot(f,auth,h); Store restored(reboot,{virgin},specs,vault,20); CHECK(!restored.load(out,generation,dek,aead,yes) && !generation && zero(out)); }
}
int main(){ testStore(); std::cout<<"vault anchored snapshot PASS\n"; }
