#pragma once
#include <hardware/gpio.h>
constexpr bool GPIO_OUT=true;
void gpio_disable_pulls(unsigned);
void gpio_put(unsigned,bool);
void busy_wait_us_32(unsigned);
std::uint32_t get_absolute_time();
inline std::uint32_t to_ms_since_boot(std::uint32_t t){ return t; }
std::uint64_t time_us_64();
