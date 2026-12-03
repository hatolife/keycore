#include "../slave.hpp"
#include "../matrix_gpio.hpp"
#include <pio_half_duplex.hpp>
#include <bus.hpp>
using namespace keycore;
using namespace ss44;
void run(){
	MatrixGpio gpio; Slave slave; gpio.init();
	PioHalfDuplex port(pio1,SplitPin,0,1);
	if(!port.init(38400)){ return; }
	SplitBusSlave<KeysPerSide,PioHalfDuplex> bus(port,2,12);
	while(true){
		const auto now=to_ms_since_boot(get_absolute_time());
		gpio.scan(slave,now,50); bus.step(now,slave.keys(),slave.rawReleased(to_ms_since_boot(get_absolute_time()))); sleep_us(50);
	}
}
int main(){ run(); return 1; }
