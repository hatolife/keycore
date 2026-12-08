#pragma once
#include <cstdint>
#include <cstddef>
#include <pico/time.h>
struct i2c_inst_t {};
int i2c_write_blocking_until(i2c_inst_t*,std::uint8_t,const std::uint8_t*,std::size_t,bool,absolute_time_t);
int i2c_read_blocking_until(i2c_inst_t*,std::uint8_t,std::uint8_t*,std::size_t,bool,absolute_time_t);
