#pragma once
#include "otp.hpp"
namespace keycore {
// KCOAのアルゴリズム番号を既存HMAC実装へ明示的に対応させる。
struct OathRecordHmac {
	bool operator()(std::uint8_t hash,const std::uint8_t* seed,std::size_t size,std::uint64_t counter,unsigned digits,std::uint32_t& code) const{
		switch(hash){
		case 0: { return hotp(OtpHash::Sha1,seed,size,counter,digits,code); }
		case 1: { return hotp(OtpHash::Sha256,seed,size,counter,digits,code); }
		case 2: { return hotp(OtpHash::Sha512,seed,size,counter,digits,code); }
		default: { return false; }
		}
	}
};
}
