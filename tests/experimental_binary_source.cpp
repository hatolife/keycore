#include "experimental_binary_source.hpp"
#include <array>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
struct Raw {
	unsigned reads=0, stop=0;
	bool stuck=false, failStart=false;
	bool start(){ reads=0; return !failStart; }
	bool sample(bool& bit){ if(stop && reads>=stop){ return false; } bit=!stuck && (reads%2); ++reads; return true; }
};
void testSource(){
	Raw raw; ExperimentalBinarySource<Raw> source(raw); std::array<unsigned char,32> out{}, expected{}, zero{};
	CHECK(!source.fill(out.data(),out.size())); raw.failStart=true; CHECK(!source.start()); raw.failStart=false;
	raw.stuck=true; CHECK(!source.start()); raw.stuck=false;
	CHECK(source.start() && raw.reads==1024);
	CHECK(!source.fill(nullptr,32) && !source.fill(out.data(),31));
	CHECK(source.fill(out.data(),out.size()) && raw.reads==5120);
	std::array<unsigned char,512> packed; packed.fill(0x55); CHECK(mbedtls_sha256(packed.data(),packed.size(),expected.data(),0)==0 && out==expected);
	CHECK(source.fill(out.data(),16) && raw.reads==9216);
	raw.stuck=true; out.fill(0xff); CHECK(!source.fill(out.data(),out.size()) && out==zero);
	raw.stuck=false; CHECK(!source.fill(out.data(),32)); CHECK(source.start());
	raw.stop=raw.reads+100; out.fill(0xff); CHECK(!source.fill(out.data(),32) && out==zero);
	raw.stop=0; CHECK(source.start() && source.fill(out.data(),32));
}
int main(){ testSource(); std::cout<<"experimental binary source tests PASS\n"; }
