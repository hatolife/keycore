#pragma once
#include <hardware/gpio.h>
#include <hardware/structs/io_bank0.h>
#include <hardware/structs/pads_bank0.h>
#include <hardware/regs/pads_bank0.h>
namespace keycore {
// ボードが登録した実行時競合判定とGPIO状態の双方を検査する。
class MonoLedNoticePort {
	using Conflict=bool(*)(unsigned);
	const Conflict conflict_;
public:
	explicit MonoLedNoticePort(Conflict conflict):conflict_(conflict){}
	bool conflict(unsigned pin) const{ return pin>=30 || !conflict_ || conflict_(pin); }
	bool unclaimed(unsigned pin) const{ return pin<30 && io_bank0_hw->io[pin].ctrl==GPIO_FUNC_NULL && !gpio_is_dir_out(pin); }
	bool owned(unsigned pin) const{
		return pin<30 && io_bank0_hw->io[pin].ctrl==GPIO_FUNC_SIO && gpio_is_dir_out(pin) && !(pads_bank0_hw->io[pin] & (PADS_BANK0_GPIO0_PUE_BITS | PADS_BANK0_GPIO0_PDE_BITS | PADS_BANK0_GPIO0_OD_BITS));
	}
	bool configure(unsigned pin,bool off){
		if(conflict(pin) || !unclaimed(pin)){ return false; }
		gpio_init(pin);
		gpio_disable_pulls(pin);
		gpio_put(pin,off);
		gpio_set_dir(pin,GPIO_OUT);
		return !conflict(pin) && owned(pin);
	}
	bool write(unsigned pin,bool high){
		if(conflict(pin) || !owned(pin)){ return false; }
		gpio_put(pin,high);
		return true;
	}
};
}
