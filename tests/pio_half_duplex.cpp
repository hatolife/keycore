#include <pio_half_duplex.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
bool fakeLine=true;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
void testPort(){
	FakePio p; PioHalfDuplex port(&p,29,0,1); std::uint8_t byte=0;
	CHECK(!port.beginTx(1)); CHECK(!port.init(0)); p.claimed[0]=true; CHECK(!port.init(38400)); p.claimed[0]=false; CHECK(port.init(38400)); CHECK(!port.init(38400)); CHECK(p.enabled[1] && !p.enabled[0] && !p.pinOutput);
	fakeLine=false; CHECK(!port.beginTx(1)); fakeLine=true; p.fifo[1].push_back(0x5a000000u); CHECK(!port.beginTx(1)); CHECK(port.read(byte)==PioHalfDuplex::ReadResult::Byte && byte==0x5a);
	CHECK(port.beginTx(2)); CHECK(p.enabled[0] && !p.enabled[1]); CHECK(!port.beginTx(1)); p.txFull=true; CHECK(!port.write(0x12)); p.txFull=false;
	CHECK(port.write(0x12)); CHECK(p.fifo[0].back()==0xedu); CHECK(!port.drained()); CHECK(port.write(0x34)); CHECK(p.fifo[0].back()==0x1cbu); CHECK(!port.write(0)); CHECK(!port.drained());
	p.irq[0]=true; CHECK(port.drained()); CHECK(p.enabled[1] && !p.enabled[0] && !p.irq[0] && !p.pinOutput);
	p.irq[5]=true; CHECK(!port.beginTx(1)); CHECK(port.read(byte)==PioHalfDuplex::ReadResult::Fault && !p.irq[5]); p.fdebug.value=2; CHECK(port.read(byte)==PioHalfDuplex::ReadResult::Fault && !p.fdebug.value);
	CHECK(port.beginTx(1)); port.abort(); CHECK(p.enabled[1] && !p.enabled[0] && !p.pinOutput); port.close(); CHECK(!p.claimed[0] && !p.claimed[1] && p.programs==0 && !p.enabled[1]); CHECK(!port.beginTx(1)); CHECK(port.init(38400));
}
int main(){ testPort(); std::cout<<"PIO port mock tests PASS\n"; }
