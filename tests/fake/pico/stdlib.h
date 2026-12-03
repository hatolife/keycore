#pragma once
#include <cstdint>
constexpr bool GPIO_IN=false;
void gpio_init(unsigned);
void gpio_set_dir(unsigned,bool);
void gpio_pull_up(unsigned);
bool gpio_get(unsigned);
std::uint32_t get_absolute_time();
inline std::uint32_t to_ms_since_boot(std::uint32_t n){ return n; }
std::uint64_t time_us_64();
