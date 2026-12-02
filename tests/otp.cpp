#include <otp.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
void testVectors(){
	const std::uint8_t seed[]="12345678901234567890";
	const std::uint8_t seed256[]="12345678901234567890123456789012";
	const std::uint8_t seed512[]="1234567890123456789012345678901234567890123456789012345678901234";
	const std::uint32_t expected[]={755224,287082,359152,969429,338314,254676,287922,162583,399871,520489};
	std::uint32_t code=0;
	for(unsigned i=0;i<10;++i){ CHECK(hotp(OtpHash::Sha1,seed,sizeof(seed)-1,i,6,code) && code==expected[i]); }
	const std::uint64_t times[]={59,1111111109,1111111111,1234567890,2000000000,20000000000ull};
	const std::uint32_t vectors[][3]={{94287082,46119246,90693936},{7081804,68084774,25091201},{14050471,67062674,99943326},{89005924,91819424,93441116},{69279037,90698825,38618901},{65353130,77737706,47863826}};
	for(unsigned i=0;i<6;++i){
		CHECK(totp(OtpHash::Sha1,seed,sizeof(seed)-1,times[i],0,30,8,code) && code==vectors[i][0]);
		CHECK(totp(OtpHash::Sha256,seed256,sizeof(seed256)-1,times[i],0,30,8,code) && code==vectors[i][1]);
		CHECK(totp(OtpHash::Sha512,seed512,sizeof(seed512)-1,times[i],0,30,8,code) && code==vectors[i][2]);
	}
	CHECK(totp(OtpHash::Sha1,seed,sizeof(seed)-1,89,30,30,6,code) && code==expected[1]);
	code=123;
	CHECK(!hotp(OtpHash::Sha1,nullptr,20,0,6,code) && code==123);
	CHECK(!hotp(OtpHash::Sha1,seed,0,0,6,code) && code==123);
	CHECK(!hotp(OtpHash::Sha1,seed,129,0,6,code) && code==123);
	CHECK(!hotp(OtpHash::Sha1,seed,20,0,7,code) && code==123);
	CHECK(!hotp(static_cast<OtpHash>(99),seed,20,0,6,code) && code==123);
	CHECK(!totp(OtpHash::Sha1,seed,20,0,1,30,6,code) && code==123);
	CHECK(!totp(OtpHash::Sha1,seed,20,59,0,0,6,code) && code==123);
}
int main(){ testVectors(); std::cout<<"OTP RFC vectors PASS\n"; }
