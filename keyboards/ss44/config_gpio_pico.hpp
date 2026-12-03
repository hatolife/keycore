#pragma once
#include "config_gpio.hpp"
#include <hardware/gpio.h>
#include <hardware/structs/io_bank0.h>
#include <hardware/structs/pads_bank0.h>
#include <hardware/regs/pads_bank0.h>
extern "C" bool keycore_ss44_led_compatible(void);
namespace ss44 {
// 実験版の専用GPIO。通常版ではこのヘッダーを使用しない。
class ConfigGpioPort {
	static constexpr unsigned Pin=8;
public:
	bool conflict() const{ return !keycore_ss44_led_compatible(); }
	bool unclaimed() const{ return io_bank0_hw->io[Pin].ctrl==GPIO_FUNC_NULL && !gpio_is_dir_out(Pin); }
	void configure(){ gpio_init(Pin); gpio_set_dir(Pin,GPIO_IN); gpio_pull_up(Pin); }
	bool owned() const{
		const auto pad=pads_bank0_hw->io[Pin];
		return io_bank0_hw->io[Pin].ctrl==GPIO_FUNC_SIO && !gpio_is_dir_out(Pin) && (pad & (PADS_BANK0_GPIO0_IE_BITS | PADS_BANK0_GPIO0_PUE_BITS | PADS_BANK0_GPIO0_PDE_BITS))==(PADS_BANK0_GPIO0_IE_BITS | PADS_BANK0_GPIO0_PUE_BITS);
	}
	bool pressed() const{ return !gpio_get(Pin); }
};
}
