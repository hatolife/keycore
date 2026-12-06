#include "conditional_presence_capture.hpp"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <vector>
using namespace ss44;
using namespace keycore;
void testDisconnect(){
	ConditionalPresenceCapture capture;
	std::vector<Event> output;
	auto emit=[&](Event e){ output.push_back(e); };
	capture.begin(3); capture.phase(true,false);
	assert(!capture.forward({0,true,10},true,true,emit));
	assert(!capture.forward({1,true,20},true,true,emit));
	assert(capture.pending());
	assert(capture.forward({22,false,30,true},false,true,emit));
	assert(capture.failed() && !capture.pending() && output.empty());
	capture.end(false,true,emit);
	assert(!capture.forward({0,false,40},true,true,emit));
	assert(!capture.forward({1,false,50},true,true,emit));
	assert(output.empty());
	capture.begin(3); capture.phase(true,false);
	assert(!capture.forward({0,true,60},true,true,emit));
	assert(capture.forward({2,true,70},true,true,emit));
	assert(output.size()==1 && output[0].key==0 && output[0].down && output[0].ms==60);
	capture.end(false,true,emit);
}
void testCancelledLocal(){
	ConditionalPresenceCapture capture;
	std::vector<Event> output;
	auto emit=[&](Event e){ output.push_back(e); };
	capture.begin(1); capture.phase(true,false);
	assert(!capture.forward({0,true,10},true,true,emit));
	assert(capture.forward({0,false,20,true},true,true,emit));
	assert(capture.failed() && !capture.pending() && output.empty());
	capture.end(false,false,emit);
	assert(capture.forward({0,false,25,true},true,true,emit));
	assert(!capture.forward({0,false,30},true,true,emit));
	assert(capture.forward({0,true,40},true,true,emit));
}
int main(){ testDisconnect(); testCancelledLocal(); }
