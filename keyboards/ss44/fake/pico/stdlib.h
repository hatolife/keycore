#pragma once
#include <cstdint>
constexpr bool GPIO_IN=false, GPIO_OUT=true;
void gpio_init(unsigned);
void gpio_set_dir(unsigned,bool);
void gpio_disable_pulls(unsigned);
void gpio_put(unsigned,bool);
void gpio_pull_up(unsigned);
bool gpio_get(unsigned);
void busy_wait_us_32(std::uint32_t);
