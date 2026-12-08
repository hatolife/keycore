#include "../keycore/auth/oath/record_output.hpp"
#include <array>
#include <cassert>
using namespace keycore;
struct Store {
	std::array<std::uint8_t,OathRecordBytes> image{};
	std::uint64_t generation=1;
	unsigned reads=0,writes=0;
	bool locked=false,available=true,writeOk=true,readOk=true;
	void set(OathKind kind,std::uint64_t counter=0){
		image={}; image[0]='K'; image[1]='C'; image[2]='O'; image[3]='A'; image[4]=1; image[5]=static_cast<std::uint8_t>(kind); image[7]=6; image[8]=kind==OathKind::Totp?30:0; image[10]=20; image[14]=1; image[288]='a'; image[544]=1;
		for(unsigned i=0;i<8;++i){ image[16+i]=static_cast<std::uint8_t>(counter>>(8*i)); }
	}
	template<class F> bool withRecord(std::uint64_t id,F fn){
		assert(!locked); ++reads; if(!available || id!=7){ return false; }
		locked=true; const bool ok=fn(image.data(),image.size(),generation); locked=false; return ok && readOk;
	}
	bool advance(std::uint64_t id,std::uint64_t gen,std::uint64_t old,std::uint64_t next){
		assert(locked && id==7 && gen==generation && next==old+1); ++writes;
		if(!writeOk){ return false; }
		if(!advanceOathRecordCounter(image.data(),image.size(),old)){ return false; }
		++generation; return true;
	}
};
void testOutput(){
	Store store; store.set(OathKind::Hotp,42); OathClock clock; OathRecordOutput output;
	bool owner=true,live=true,drop=false; unsigned calls=0; std::uint64_t counter=0; std::uint32_t code=99,value=123456; unsigned digits=8;
	auto grant=[&](std::uint64_t,OathOutput,OathEvidence& out){ out={true,owner,true,true,false}; return true; };
	auto alive=[&](std::uint64_t,OathOutput){ return live; };
	auto calc=[&](unsigned hash,const std::uint8_t* seed,std::size_t size,std::uint64_t n,unsigned d,std::uint32_t& out){ assert(hash==0 && seed[0]==1 && size==20 && d==6); ++calls; counter=n; out=value; if(drop){ live=false; } return true; };
	auto get=[&](std::uint64_t now){ return output.get(store,clock,7,OathOutput::Display,{true,true},now,grant,alive,calc,code,digits); };
	owner=false; assert(!get(0) && store.reads==0); owner=true;
	assert(get(0) && code==123456 && digits==6 && counter==42 && store.writes==1 && store.image[16]==43);
	assert(!get(4999) && calls==1);
	code=99; digits=8; store.writeOk=false; assert(!get(5000) && code==99 && digits==8 && store.image[16]==43); store.writeOk=true;
	drop=true; assert(!get(10000) && store.writes==2 && store.image[16]==43); drop=false; live=true;
	value=1000000; assert(!get(15000) && store.writes==2); value=123456;
	store.readOk=false; assert(!get(20000) && store.image[16]==44 && code==99); store.readOk=true;
	store.set(OathKind::Hotp,UINT64_MAX-1); assert(get(25000) && counter==UINT64_MAX-1); const auto exhausted=store.writes; assert(!get(30000) && store.writes==exhausted);
	store.set(OathKind::Totp); assert(!get(35000) && store.writes==exhausted);
	assert(clock.synchronize(40000,30001,100,true,true)); assert(!get(40000));
	assert(get(45000) && counter==1 && store.writes==exhausted);
	store.image[0]=0; assert(!get(50000) && store.writes==exhausted);
}
void testPolicyOutput(){
	// 出力禁止・追加認証不足ではHMAC計算もHOTP保存も行わない。最低条件は従来どおり。
	for(unsigned mode=0;mode<5;++mode){
		for(unsigned evidence=0;evidence<16;++evidence){
			for(unsigned policy=0;policy<8;++policy){
				Store store; store.set(OathKind::Hotp,42); store.image[4]=2;
				const auto bit=std::uint8_t(1u<<mode); if(policy&1){ store.image[24]=bit&0x0f; }
				if(policy&2){ store.image[25]=store.image[24]; } if(policy&4){ store.image[26]=store.image[24]; }
				const auto selected=static_cast<OathOutput>(mode); OathEvidence e{bool(evidence&1),bool(evidence&2),bool(evidence&4),bool(evidence&8),false};
				OathClock clock; OathRecordOutput output; std::uint32_t code=99; unsigned digits=8,calls=0,grants=0;
				const auto grant=[&](std::uint64_t,OathOutput,OathEvidence& out){ ++grants; out=e; return true; };
				const auto calc=[&](auto,const auto*,auto,auto,auto,std::uint32_t& out){ ++calls; out=123456; return true; };
				const bool base=e.unlocked && (mode==0 || mode==1?e.secureOwner:mode==2?e.physical:mode==3?e.secureOwner && e.physical:false);
				const bool expected=base && (policy&1) && (!(policy&2) || e.freshAuth) && (!(policy&4) || e.physical);
				const bool ok=output.get(store,clock,7,selected,{},0,grant,[](auto,auto){ return true; },calc,code,digits);
				assert(ok==expected && calls==unsigned(expected) && store.writes==unsigned(expected) && grants<=1);
				assert(store.image[16]==(expected?43:42) && code==(expected?123456u:99u) && digits==(expected?6u:8u));
			}
		}
	}
}
void testClockBoundary(){
	OathClock clock; std::uint64_t counter=99;
	assert(clock.synchronize(0,29900,100,true,true)); assert(!clock.readCounter(0,30,counter) && counter==99);
	assert(!clock.readCounter(100,30,counter)); assert(clock.readCounter(300,30,counter) && counter==1);
	assert(!clock.readCounter(301,0,counter));
}
int main(){ testOutput(); testPolicyOutput(); testClockBoundary(); }
