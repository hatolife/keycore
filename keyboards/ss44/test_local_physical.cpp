#include "local_physical.hpp"
#include "board.hpp"
#include <matrix.hpp>
#include <config_physical_controller.hpp>
#include <cstdlib>
#include <iostream>
using namespace ss44;
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
void testInput(){
	std::array<Debounce,KeysPerSide> states{};
	Matrix matrix(MatrixMap.data(),states.data(),Rows,Cols,states.size()); LocalPhysicalInput<KeysPerSide> input; LocalPhysicalSample sample;
	ConfigPhysicalController controller({ConfigGestureKind::ChordHold,(1u<<0)|(1u<<21),100,150},0x3fffffu); ConfigPermissionContext context{1,1,true};
	std::uint32_t now=0,raw=0; std::size_t row=0; unsigned events=0;
	auto scan=[&](){ matrix.scan(now,10,[&](std::size_t r){ row=r; },[&](std::size_t c){ return (raw&(1u<<(row*Cols+c)))!=0; },[](std::size_t){},[&](Event){ ++events; }); input.capture(now,states); CHECK(input.take(sample) && sample.now==now && !input.take(sample)); const bool result=controller.sample(context,sample.raw,sample.stable,sample.now); now+=5; return result; };
	CHECK(!input.take(sample)); raw=(1u<<22)|(1u<<23); for(unsigned i=0;i<5;++i){ CHECK(!scan()); CHECK(!sample.raw && !sample.stable); }
	raw|=(1u<<0)|(1u<<21); CHECK(!scan() && sample.raw==((1u<<0)|(1u<<21)) && !sample.stable); CHECK(!scan() && !sample.stable); CHECK(!scan() && sample.stable==sample.raw && events==2);
	for(unsigned i=0;i<19;++i){ CHECK(!scan()); } CHECK(scan() && controller.poll(context,now));
	CHECK(controller.requestSave(context,now,1)); for(unsigned i=0;i<30;++i){ CHECK(!scan()); }
	raw=0; for(unsigned i=0;i<8;++i){ CHECK(!scan()); } raw=(1u<<0)|(1u<<21); for(unsigned i=0;i<22;++i){ CHECK(!scan()); } CHECK(scan()); CHECK(controller.claimSave(context,now,1));
	input.capture(now,states); input.reset(); CHECK(!input.take(sample));
}
int main(){ testInput(); std::cout<<"SS44 local physical sample tests PASS\n"; }
