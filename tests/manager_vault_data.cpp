#include <manager_vault_data.hpp>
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
void testRecord(){
	Aead aead; Rng rng; VaultDataBinding binding; binding.vault.fill(7); binding.record=2; binding.generation=3;
	SecretBuffer<32> dek,plain,out,wrong; fill(dek,0x11); fill(plain,0x22); fill(wrong,0x33);
	VaultDataImage<32> image; CHECK(sealVaultData(image,binding,dek,plain,aead,rng));
	const std::uint8_t expected[48]={0xce,0x41,0xac,0xca,0xd9,0xee,0x95,0x4d,0x66,0x67,0xcb,0x02,0x64,0xde,0x74,0x62,0x23,0x36,0x80,0x49,0x2f,0x56,0xb1,0x81,0xe8,0x5a,0x56,0x13,0xed,0x1b,0xad,0x22,0xd7,0x0a,0xf7,0xac,0x9e,0xd6,0xe9,0xab,0x11,0x6e,0x29,0xc1,0x5f,0x41,0x2d,0xcf};
	CHECK(std::memcmp(image.bytes.data()+45,expected,sizeof(expected))==0);
	auto open=[&](const VaultDataImage<32>& value,const VaultDataBinding& b,const SecretBuffer<32>& key){ return openVaultData(out,b,key,value.bytes.data(),value.bytes.size(),aead); };
	CHECK(open(image,binding,dek) && std::memcmp(out.data(),plain.data(),32)==0);
	CHECK(!open(image,binding,wrong) && zero(out));
	for(std::size_t i=0;i<image.bytes.size();++i){ auto bad=image; bad.bytes[i]^=1; fill(out,0xff); CHECK(!open(bad,binding,dek) && zero(out)); }
	for(std::size_t i=0;i<image.bytes.size();++i){ fill(out,0xff); CHECK(!openVaultData(out,binding,dek,image.bytes.data(),i,aead) && zero(out)); }
	CHECK(!openVaultData(out,binding,dek,image.bytes.data(),image.bytes.size()+1,aead));
	auto different=binding; ++different.generation; CHECK(!open(image,different,dek));
	different=binding; ++different.record; CHECK(!open(image,different,dek));
	different=binding; ++different.vault[0]; CHECK(!open(image,different,dek));
	auto old=image; CHECK(!sealVaultData(image,binding,dek,plain,aead,[](std::uint8_t*,std::size_t){ return false; }) && image.bytes==old.bytes);
	CHECK(!sealVaultData(image,binding,dek,plain,aead,[](std::uint8_t* p,std::size_t n){ std::memset(p,0,n); return true; }) && image.bytes==old.bytes);
	CHECK(!sealVaultData(image,binding,dek,dek,aead,rng)); CHECK(!openVaultData(dek,binding,dek,image.bytes.data(),image.bytes.size(),aead));
	CHECK(sealVaultData(image,binding,dek,plain,aead,rng) && image.bytes!=old.bytes); CHECK(open(image,binding,dek));
}
template<std::size_t N> void testSize(){
	Aead aead; Rng rng; VaultDataBinding binding; binding.vault.fill(7); binding.record=1; binding.generation=1;
	SecretBuffer<32> dek; SecretBuffer<N> plain,out; fill(dek,0x11); fill(plain,0x22); VaultDataImage<N> image;
	CHECK(sealVaultData(image,binding,dek,plain,aead,rng)); CHECK(openVaultData(out,binding,dek,image.bytes.data(),image.bytes.size(),aead)); CHECK(std::memcmp(out.data(),plain.data(),N)==0);
}
int main(){ testRecord(); testSize<1>(); testSize<4096>(); }
