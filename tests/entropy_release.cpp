#include "capture_mode.hpp"
#include "timing_entropy.hpp"
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using Mode=EntropyCaptureMode<TimingEntropy>;
// 収集中止後の安定解放は同一の有効な通信世代で確認する。
void testReleaseGeneration(){
	TimingEntropy c; Mode mode(c);
	CHECK(mode.begin(1,1,true,true)); mode.cancel();
	mode.poll(2,1,true,true);
	mode.poll(2+Mode::releaseUs,2,true,true); CHECK(mode.blocked());
	mode.poll(2+2*Mode::releaseUs,2,true,true); CHECK(!mode.blocked());
	CHECK(mode.begin(50000,2,true,true)); mode.cancel();
	mode.poll(50001,0,true,true); mode.poll(50001+Mode::releaseUs,0,true,true); CHECK(mode.blocked());
	mode.poll(80000,3,true,true); mode.poll(80000+Mode::releaseUs,3,true,true); CHECK(!mode.blocked());
}
// 終了要求の後に古い時刻を受け取っても解放時間として扱わない。
void testFinishClock(){
	TimingEntropy c; Mode mode(c); unsigned mixes=0;
	auto sink=[&](const unsigned char*,std::size_t size){ CHECK(size==32); ++mixes; return true; };
	CHECK(mode.begin(10,1,true,true));
	for(unsigned i=0;i<=Mode::minIntervals;++i){ mode.localEdge(20+i); }
	CHECK(mode.finish(100000,1,true,sink) && mixes==1 && !c.active());
	mode.poll(30,1,true,true); mode.poll(30+Mode::releaseUs,1,true,true); CHECK(mode.blocked());
	mode.poll(30+2*Mode::releaseUs,1,true,true); CHECK(!mode.blocked());
}
int main(){ testReleaseGeneration(); testFinishClock(); std::cout<<"entropy release boundary PASS\n"; }
