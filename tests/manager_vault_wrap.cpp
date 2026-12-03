#include <manager_vault_format.hpp>
#ifdef KEYCORE_VAULT_TEST_MBEDTLS
#include <manager_vault_mbedtls.hpp>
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
// ホスト専用の独立実装。製品ではMbed TLS接続を使用する。
class Aead {
	struct Context { EVP_CIPHER_CTX* ctx=EVP_CIPHER_CTX_new(); ~Context(){ EVP_CIPHER_CTX_free(ctx); } };
public:
	bool seal(const std::uint8_t* key,const std::uint8_t* nonce,const std::uint8_t* aad,std::size_t size,const std::uint8_t* in,std::uint8_t* out,std::uint8_t* tag){
		Context c; int n=0,m=0; std::uint8_t tail[16]{};
		return c.ctx && EVP_EncryptInit_ex(c.ctx,EVP_aes_256_gcm(),nullptr,key,nonce)==1 && EVP_EncryptUpdate(c.ctx,nullptr,&n,aad,static_cast<int>(size))==1 && EVP_EncryptUpdate(c.ctx,out,&n,in,32)==1 && n==32 && EVP_EncryptFinal_ex(c.ctx,tail,&m)==1 && m==0 && EVP_CIPHER_CTX_ctrl(c.ctx,EVP_CTRL_GCM_GET_TAG,16,tag)==1;
	}
	bool open(const std::uint8_t* key,const std::uint8_t* nonce,const std::uint8_t* aad,std::size_t size,const std::uint8_t* in,const std::uint8_t* tag,std::uint8_t* out){
		Context c; int n=0,m=0; SecretBuffer<16> tail;
		return c.ctx && EVP_DecryptInit_ex(c.ctx,EVP_aes_256_gcm(),nullptr,key,nonce)==1 && EVP_DecryptUpdate(c.ctx,nullptr,&n,aad,static_cast<int>(size))==1 && EVP_DecryptUpdate(c.ctx,out,&n,in,32)==1 && n==32 && EVP_CIPHER_CTX_ctrl(c.ctx,EVP_CTRL_GCM_SET_TAG,16,const_cast<std::uint8_t*>(tag))==1 && EVP_DecryptFinal_ex(c.ctx,tail.data(),&m)==1 && m==0;
	}
};
#endif
struct Rng { unsigned next=1; unsigned calls=0, failAt=0; bool operator()(std::uint8_t* out,std::size_t size){ if(++calls==failAt){ return false; } for(std::size_t i=0;i<size;++i){ out[i]=static_cast<std::uint8_t>(next++); } return true; } };
bool equal(const SecretBuffer<32>& a,const SecretBuffer<32>& b){ return std::memcmp(a.data(),b.data(),a.size())==0; }
void fill(SecretBuffer<32>& b,std::uint8_t value){ std::memset(b.data(),value,b.size()); }
void testWrap(){
	Aead aead; Rng rng; VaultBinding owner; owner.vault.fill(7); owner.generation=1;
	SecretBuffer<32> key,dek,out,wrong; fill(key,0x11); fill(dek,0x22); fill(wrong,0x33);
	WrappedVaultKey record; CHECK(wrapVaultKey(record,owner,key,dek,aead,rng));
	const std::uint8_t expected[48]={0xdf,0xdd,0x4e,0x8d,0x48,0x54,0xd0,0x93,0xbb,0x7b,0xbf,0x62,0x34,0xb0,0xc5,0x65,0xab,0xc3,0xec,0x98,0xe3,0x9d,0x15,0xc4,0xfc,0x01,0x32,0x5f,0xd5,0x52,0xc7,0x38,0xbc,0x2e,0x80,0x37,0xcc,0xf6,0x83,0x63,0xf5,0x17,0x15,0xb9,0x45,0x97,0x19,0xac};
	CHECK(std::memcmp(record.ciphertext.data(),expected,32)==0 && std::memcmp(record.tag.data(),expected+32,16)==0);
	CHECK(unwrapVaultKey(out,record,owner,key,aead) && equal(out,dek));
	CHECK(!unwrapVaultKey(out,record,owner,wrong,aead) && !vault_wrap_detail::nonzero(out));
	for(unsigned i=0;i<7;++i){
		auto bad=record; auto expected=owner;
		switch(i){ case 0: bad.version=2; break; case 1: bad.nonce[0]^=1; break; case 2: bad.ciphertext[0]^=1; break; case 3: bad.tag[0]^=1; break; case 4: ++bad.binding.generation; ++expected.generation; break; case 5: bad.binding.vault[0]^=1; expected.vault[0]^=1; break; case 6: bad.binding.purpose=expected.purpose=VaultUnlock::Recovery; break; }
		fill(out,0xff); CHECK(!unwrapVaultKey(out,bad,expected,key,aead) && !vault_wrap_detail::nonzero(out));
	}
	const auto nonce=record.nonce; CHECK(!wrapVaultKey(record,owner,key,dek,aead,[](std::uint8_t*,std::size_t){ return false; }) && record.nonce==nonce);
	CHECK(!wrapVaultKey(record,owner,key,key,aead,rng));
}
void testRecovery(){
	Aead aead; VaultBinding owner; owner.vault.fill(7); owner.generation=1;
	SecretBuffer<32> ownerKey,newKey,token,nextToken,oldDek,newDek,oldProtection,newProtection,wrong; fill(ownerKey,0x11); fill(newKey,0x22); fill(wrong,0x33);
	VaultKeySlots current,next; Rng rng;
	CHECK(prepareInitialVault(current,token,owner,ownerKey,aead,rng)); CHECK(deriveRecoveryWrappingKey(token,oldProtection));
	CHECK(unwrapVaultKey(oldDek,current.owner,owner,ownerKey,aead)); auto recovery=owner; recovery.purpose=VaultUnlock::Recovery;
	CHECK(unwrapVaultKey(newDek,current.recovery,recovery,oldProtection,aead) && equal(newDek,oldDek));
	CHECK(!prepareVaultRecovery(next,nextToken,current,owner,wrong,newKey,aead,rng) && !vault_wrap_detail::nonzero(nextToken));
	CHECK(!prepareVaultRecovery(next,nextToken,current,owner,token,newKey,aead,[&](std::uint8_t* out,std::size_t n){ std::copy_n(token.data(),n,out); return true; }) && !vault_wrap_detail::nonzero(nextToken));
	CHECK(!prepareInitialVault(next,nextToken,owner,newKey,aead,[](std::uint8_t* out,std::size_t n){ std::memset(out,7,n); return true; }) && !vault_wrap_detail::nonzero(nextToken));
	for(unsigned i=1;i<=3;++i){ Rng failing; failing.next=100; failing.failAt=i; CHECK(!prepareVaultRecovery(next,nextToken,current,owner,token,newKey,aead,failing) && next.owner.version==0 && !vault_wrap_detail::nonzero(nextToken)); }
	rng.next=100; CHECK(prepareVaultRecovery(next,nextToken,current,owner,token,newKey,aead,rng)); CHECK(!equal(token,nextToken)); CHECK(deriveRecoveryWrappingKey(nextToken,newProtection));
	++owner.generation; ++recovery.generation;
	CHECK(unwrapVaultKey(newDek,next.owner,owner,newKey,aead) && equal(newDek,oldDek));
	CHECK(unwrapVaultKey(newDek,next.recovery,recovery,newProtection,aead) && equal(newDek,oldDek));
	CHECK(!unwrapVaultKey(newDek,next.recovery,recovery,oldProtection,aead) && !vault_wrap_detail::nonzero(newDek));
	CHECK(!unwrapVaultKey(newDek,next.owner,owner,ownerKey,aead)); CHECK(!unwrapVaultKey(newDek,current.recovery,recovery,oldProtection,aead));
	CHECK(!prepareInitialVault(next,nextToken,owner,newKey,aead,rng));
}
void testFormat(){
	Aead aead; VaultBinding owner; owner.vault.fill(7); owner.generation=1;
	SecretBuffer<32> key,token,dek; fill(key,0x11); VaultKeySlots slots,parsed; Rng rng;
	CHECK(prepareInitialVault(slots,token,owner,key,aead,rng)); VaultSlotsImage image{},encoded{};
	CHECK(encodeVaultSlots(image,slots,owner)); CHECK(decodeVaultSlots(parsed,owner,image.data(),image.size()));
	CHECK(encodeVaultSlots(encoded,parsed,owner) && encoded==image);
	CHECK(unwrapVaultKey(dek,parsed.owner,owner,key,aead));
	for(std::size_t n=0;n<image.size();++n){ CHECK(!decodeVaultSlots(parsed,owner,image.data(),n)); }
	CHECK(!decodeVaultSlots(parsed,owner,image.data(),image.size()+1));
	for(unsigned i=0;i<26;++i){ auto bad=image; bad[i]^=1; CHECK(!decodeVaultSlots(parsed,owner,bad.data(),bad.size())); bad=image; bad[86+i]^=1; CHECK(!decodeVaultSlots(parsed,owner,bad.data(),bad.size())); }
	auto bad=image; bad[70]^=1; CHECK(decodeVaultSlots(parsed,owner,bad.data(),bad.size()) && !unwrapVaultKey(dek,parsed.owner,owner,key,aead) && !vault_wrap_detail::nonzero(dek));
	++owner.generation; CHECK(!decodeVaultSlots(parsed,owner,image.data(),image.size()) && !encodeVaultSlots(encoded,slots,owner) && encoded==image);
}
int main(){ testWrap(); testRecovery(); testFormat(); std::cout<<"manager vault wrap/recovery tests PASS\n"; }
