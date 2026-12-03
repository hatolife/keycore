#include "../keycore/auth/oath/format.hpp"
#include <cassert>
#include <cstring>
using namespace keycore;
int main(){
	std::uint8_t out[8]{};
	assert(formatOathCode(42,6,out,6) && !std::memcmp(out,"000042",6));
	assert(formatOathCode(0,8,out,8) && !std::memcmp(out,"00000000",8));
	assert(formatOathCode(99999999,8,out,8) && !std::memcmp(out,"99999999",8));
	assert(!formatOathCode(100000000,8,out,8) && !std::memcmp(out,"99999999",8));
	assert(!formatOathCode(1000000,6,out,6));
	assert(!formatOathCode(0,7,out,7));
	assert(!formatOathCode(0,6,nullptr,6));
	assert(!formatOathCode(0,6,out,8));
	for(unsigned i=0;i<256;++i){
		std::uint8_t usage=0xff;
		const bool ok=oathDigitUsage(static_cast<std::uint8_t>(i),usage);
		assert(ok==(i>='0' && i<='9'));
		if(ok){ assert(usage==(i=='0'?0x27:0x1e + i-'1') && usage!=0x28); }else{ assert(usage==0xff); }
	}
}
