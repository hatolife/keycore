#include <record_output.hpp>
#include <record_hmac.hpp>
#include <array>
#include <cstdlib>
#include <cstring>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
// RFC試験値を用いる保存庫の模擬実装。実際の永続化や暗号化は行わない。
struct Store {
	std::array<std::uint8_t,OathRecordBytes> image{};
	std::uint64_t generation=1;
	bool locked=false,commit=true;
	unsigned writes=0;
	void set(OathKind kind,std::uint8_t hash,const char* seed,unsigned digits){
		image={}; image[0]='K'; image[1]='C'; image[2]='O'; image[3]='A'; image[4]=1; image[5]=static_cast<std::uint8_t>(kind); image[6]=hash; image[7]=digits;
		if(kind==OathKind::Totp){ image[8]=30; }
		image[10]=static_cast<std::uint8_t>(std::strlen(seed)); image[14]=1; image[288]='a'; std::memcpy(image.data()+544,seed,image[10]);
	}
	template<class F> bool withRecord(std::uint64_t id,F fn){
		CHECK(!locked); if(id!=7){ return false; }
		locked=true; const bool ok=fn(image.data(),image.size(),generation); locked=false; return ok;
	}
	bool advance(std::uint64_t id,std::uint64_t gen,std::uint64_t old,std::uint64_t next){
		CHECK(locked && id==7 && gen==generation && next==old+1);
		if(!commit || !advanceOathRecordCounter(image.data(),image.size(),old)){ return false; }
		++generation; ++writes; return true;
	}
};
void testVectors(){
	const char* seeds[]={"12345678901234567890","12345678901234567890123456789012","1234567890123456789012345678901234567890123456789012345678901234"};
	const std::uint32_t expected[]={94287082,46119246,90693936};
	Store store; OathClock clock; OathRecordOutput output; std::uint32_t code=0; unsigned digits=0;
	bool owner=true;
	auto grant=[&](std::uint64_t,OathOutput,OathEvidence& out){ out={true,owner,true,true,false}; return true; };
	auto live=[](std::uint64_t,OathOutput){ return true; };
	auto get=[&](std::uint64_t now){ return output.get(store,clock,7,OathOutput::Display,{true,true},now,grant,live,OathRecordHmac{},code,digits); };
	for(unsigned i=0;i<3;++i){
		const auto now=i*5000u; CHECK(clock.synchronize(now,59000,0,true,true)); store.set(OathKind::Totp,i,seeds[i],8);
		CHECK(get(now) && code==expected[i] && digits==8 && !store.writes);
	}
	store.set(OathKind::Hotp,0,seeds[0],6);
	owner=false; CHECK(!get(15000)); owner=true;
	CHECK(get(15000) && code==755224 && digits==6 && store.writes==1 && store.image[16]==1);
	store.commit=false; CHECK(!get(20000) && code==755224 && store.writes==1 && store.image[16]==1);
	store.commit=true; CHECK(get(25000) && code==287082 && store.writes==2 && store.image[16]==2);
	code=99; CHECK(!OathRecordHmac{}(3,store.image.data()+544,20,0,6,code) && code==99);
}
int main(){ testVectors(); std::cout<<"OATH record HMAC PASS\n"; }
