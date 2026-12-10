#pragma once
#include "manager_tls_identity_store.hpp"
#include <mbedtls/md.h>
#include <algorithm>

namespace keycore_test {
using namespace keycore;
// 独立アンカーとFlashの模擬。鍵生成・認証暗号・TLSには実ライブラリを使用する。
struct IdentityFlash {
	std::array<std::array<std::uint8_t,1536>,2> banks{}; std::size_t budget=1536;
	IdentityFlash(){ for(auto& bank:banks){ bank.fill(0xff); } }
	bool read(unsigned s,std::size_t p,std::uint8_t* out,std::size_t n){ if(s>=2 || p>1536 || n>1536-p){ return false; } std::copy_n(banks[s].data()+p,n,out); return true; }
	bool erase(unsigned s){ if(s>=2){ return false; } banks[s].fill(0xff); return true; }
	bool program(unsigned s,std::size_t p,const std::uint8_t* in,std::size_t n){ if(s>=2 || p>1536 || n>1536-p){ return false; } for(std::size_t i=0;i<n;++i){ if(!budget || (banks[s][p+i]&in[i])!=in[i]){ return false; } --budget; banks[s][p+i]&=in[i]; } return true; }
};
struct IdentityAuth {
	SecretBuffer<32> key;
	bool mac(const std::uint8_t* p,std::size_t n,std::uint8_t* out){ return mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256),key.data(),key.size(),p,n,out)==0; }
};
struct IdentityAnchor {
	OwnerAnchor current{}; OwnerAnchorWrite result=OwnerAnchorWrite::Saved; bool saved=false;
	bool load(OwnerAnchor& out){ out=current; return true; }
	template<class Guard> OwnerAnchorWrite replace(const OwnerAnchor& before,const OwnerAnchor& after,Guard guard){ if(!(before==current)){ return OwnerAnchorWrite::Conflict; } if(!guard()){ return OwnerAnchorWrite::Denied; } if(result==OwnerAnchorWrite::Saved || saved){ current=after; } return result; }
};
}
