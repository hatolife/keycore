#pragma once
#include "board.hpp"
#include <pico/stdlib.h>
namespace ss44 {
// COL2ROWは選択行だけLowに駆動し、他の行をHi-Zにする。
class MatrixGpio {
public:
	void init(){
		for(auto pin:RowPins){ gpio_init(pin); gpio_set_dir(pin,GPIO_IN); gpio_disable_pulls(pin); gpio_put(pin,false); }
		for(auto pin:ColPins){ gpio_init(pin); gpio_set_dir(pin,GPIO_IN); gpio_pull_up(pin); }
	}
	template<class Device> void scan(Device& device,std::uint32_t now,std::uint32_t debounce){
		device.scan(now,debounce,[](std::size_t r){ gpio_set_dir(RowPins[r],GPIO_OUT); busy_wait_us_32(30); },[](std::size_t c){ return !gpio_get(ColPins[c]); },[](std::size_t r){ gpio_set_dir(RowPins[r],GPIO_IN); });
	}
};
}
