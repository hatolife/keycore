#pragma once
#include <pico/stdlib.h>
#include "board.hpp"

namespace sss44 { namespace {
struct Pins {
	void init(){
		for(unsigned pin:Rows){ gpio_init(pin); gpio_disable_pulls(pin); gpio_put(pin,false); gpio_set_input_enabled(pin,false); }
		for(unsigned pin:Cols){ gpio_init(pin); gpio_pull_up(pin); }
	}
	void select(unsigned pin){ gpio_set_dir(pin,GPIO_OUT); busy_wait_us_32(8); }
	bool low(unsigned pin){ return !gpio_get(pin); }
	void release(unsigned pin){ gpio_set_dir(pin,GPIO_IN); }
};
}}
