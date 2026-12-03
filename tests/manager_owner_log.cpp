#include "manager_owner_log.hpp"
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
	std::array<std::uint8_t,1536> bytes;
	std::size_t budget=bytes.size(); bool readable=true;
	Flash(){ bytes.fill(0xff); }
	bool read(std::size_t off,std::uint8_t* out,std::size_t n){ if(!readable || off+n>bytes.size() || n!=256 || off%256){ return false; } std::copy_n(bytes.data()+off,n,out); return true; }
	bool program(std::size_t off,const std::uint8_t* p,std::size_t n){
		if(off+n>bytes.size() || n!=256 || off%256){ return false; }
		for(std::size_t i=0;i<n;++i){ if(!budget || (bytes[off+i]&p[i])!=p[i]){ return false; } --budget; bytes[off+i]&=p[i]; } return true;
	}
};
using Log=ManagerOwnerLog<252,256,3,Flash,Auth>;
using W=OwnerLogWrite; using S=OwnerLogState;
void testLog(){
	Auth auth; auth.key.fill(0x42); Flash flash; Log log(flash,auth); Log::Payload a{},b{},c{},out{}; a.fill(1); b.fill(2); c.fill(3); auto yes=[](){ return true; };
	CHECK(Log::recordBytes()==512 && Log::regionBytes()==1536);
	CHECK(log.load(out)==S::Empty && out==Log::Payload{});
	CHECK(log.append(&a,b,yes)==W::Conflict); CHECK(log.append(nullptr,a,[](){ return false; })==W::Denied);
	CHECK(log.append(nullptr,a,yes)==W::Saved && log.load(out)==S::Ready && out==a);
	CHECK(log.append(nullptr,b,yes)==W::Conflict && log.append(&b,c,yes)==W::Conflict);
	const auto baseline=flash;
	for(std::size_t cut=0;cut<=512;++cut){
		Flash f=baseline; f.budget=cut; Log writer(f,auth); const auto result=writer.append(&a,b,yes); Log reboot(f,auth); out=c;
		if(cut==512){ CHECK(result==W::Saved && reboot.load(out)==S::Ready && out==b); }
		else if(cut==0){ CHECK(result==W::Uncertain && writer.load(out)==S::Fault && reboot.load(out)==S::Ready && out==a); }
		else { CHECK(result==W::Uncertain && reboot.load(out)==S::Fault && out==c); }
	}
	CHECK(log.append(&a,b,yes)==W::Saved && log.load(out)==S::Ready && out==b);
	const auto second=flash;
	for(std::size_t i=0;i<1024;++i){ Flash f=second; f.bytes[i]^=1; Log reboot(f,auth); out=c; CHECK(reboot.load(out)==S::Fault && out==c); }
	{ Flash f=second; std::fill_n(f.bytes.data(),512,0xff); Log reboot(f,auth); CHECK(reboot.load(out)==S::Fault); }
	{ Auth wrong; Log reboot(flash,wrong); CHECK(reboot.load(out)==S::Fault); }
	{ Flash f=baseline; Log writer(f,auth); unsigned calls=0; CHECK(writer.append(&a,b,[&](){ return ++calls==1; })==W::Uncertain); Log reboot(f,auth); CHECK(reboot.load(out)==S::Fault); }
	{ Flash f=second; f.readable=false; Log reboot(f,auth); CHECK(reboot.load(out)==S::Fault); f.readable=true; CHECK(reboot.load(out)==S::Fault); }
	CHECK(log.append(&b,c,yes)==W::Saved && log.append(&c,a,yes)==W::Full && log.load(out)==S::Ready && out==c);
}
int main(){ testLog(); std::cout<<"owner log PASS\n"; }
