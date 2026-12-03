#include <history_capacity.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
void testGeometry(){
	HistoryCapacityGeometry g{896,64,32,256,4096,8192};
	const auto a=estimateHistoryCapacity(g,3,3);
	CHECK(a.status==HistoryCapacityStatus::Insufficient && a.payloadBytes==5792 && a.journalBytes==6144 && a.bankBytes==8192 && a.requiredBytes==16384 && a.remainingBytes==0);
	g.reservedBytes=16384;
	const auto b=estimateHistoryCapacity(g,3,3);
	CHECK(b.status==HistoryCapacityStatus::Fits && b.requiredBytes==16384 && b.remainingBytes==0);
	const auto c=estimateHistoryCapacity(g,0,1);
	CHECK(c.status==HistoryCapacityStatus::Fits && c.requiredBytes==8192 && c.remainingBytes==8192);
	CHECK(estimateHistoryCapacity(g,0,0).status==HistoryCapacityStatus::Invalid);
	g.reservedBytes=8193; CHECK(estimateHistoryCapacity(g,3,3).status==HistoryCapacityStatus::Invalid);
	g.reservedBytes=0; CHECK(estimateHistoryCapacity(g,3,3).status==HistoryCapacityStatus::Insufficient);
	g.pageBytes=0; CHECK(estimateHistoryCapacity(g,3,3).status==HistoryCapacityStatus::Invalid);
	g.pageBytes=300; CHECK(estimateHistoryCapacity(g,3,3).status==HistoryCapacityStatus::Invalid);
	g.pageBytes=256; g.sectorBytes=0; CHECK(estimateHistoryCapacity(g,3,3).status==HistoryCapacityStatus::Invalid);
}
void testOverflow(){
	constexpr auto m=std::numeric_limits<std::uint32_t>::max();
	HistoryCapacityGeometry g{896,64,32,256,4096,16384};
	CHECK(estimateHistoryCapacity(g,m,1).status==HistoryCapacityStatus::Overflow);
	CHECK(estimateHistoryCapacity(g,m-1,1).status==HistoryCapacityStatus::Overflow);
	g.imageBytes=m; CHECK(estimateHistoryCapacity(g,0,1).status==HistoryCapacityStatus::Overflow);
	g.entryMetadataBytes=0; g.bankMetadataBytes=0; g.imageBytes=m-12; CHECK(estimateHistoryCapacity(g,0,1).status==HistoryCapacityStatus::Overflow);
	g.imageBytes=0x80000000u; CHECK(estimateHistoryCapacity(g,0,1).status==HistoryCapacityStatus::Overflow);
}
void testMonotonic(){
	HistoryCapacityGeometry g{896,64,32,256,4096,65536};
	for(std::uint32_t h=0;h<32;++h){
		for(std::uint32_t p=1;p<32;++p){
			const auto a=estimateHistoryCapacity(g,h,p), b=estimateHistoryCapacity(g,h+1,p), c=estimateHistoryCapacity(g,h,p+1);
			CHECK(a.requiredBytes && a.requiredBytes<=b.requiredBytes && a.requiredBytes<=c.requiredBytes);
			CHECK(a.bankBytes%g.sectorBytes==0 && a.journalBytes%g.pageBytes==0 && a.requiredBytes==2*a.bankBytes && a.journalBytes<=a.bankBytes);
			CHECK((a.status==HistoryCapacityStatus::Fits)==(a.requiredBytes<=g.reservedBytes));
		}
	}
}
int main(){ testGeometry(); testOverflow(); testMonotonic(); }
