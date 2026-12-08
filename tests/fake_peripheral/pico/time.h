#pragma once
#include <cstdint>
using absolute_time_t=std::uint64_t;
absolute_time_t make_timeout_time_us(std::uint64_t timeout);
bool time_reached(absolute_time_t deadline);
