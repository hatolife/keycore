#pragma once
#include "slave.hpp"
#include "matrix_gpio.hpp"
#include <pio_half_duplex.hpp>
#include <bus.hpp>
namespace ss44 {
// 固定Slave版と共通UF2のSlave分岐で同じ走査・通信処理を使用する。
[[noreturn]] inline void runSlave(){
	MatrixGpio gpio; Slave slave; gpio.init();
	keycore::PioHalfDuplex port(pio1,SplitPin,0,1);
	if(!port.init(38400)){ while(true){ sleep_ms(100); } }
	keycore::SplitBusSlave<KeysPerSide,keycore::PioHalfDuplex> bus(port,2,12);
	while(true){
		const auto now=to_ms_since_boot(get_absolute_time());
		gpio.scan(slave,now,50); bus.step(now,slave.keys(),slave.rawReleased(to_ms_since_boot(get_absolute_time())),[&](std::uint8_t ms,std::uint32_t){ return slave.configureInputDebounce(ms,to_ms_since_boot(get_absolute_time())); }); sleep_us(50);
	}
}
}
