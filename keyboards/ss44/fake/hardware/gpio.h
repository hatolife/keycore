#pragma once
#include <cstdint>
enum { GPIO_FUNC_NULL=31, GPIO_FUNC_SIO=5, GPIO_IN=0 };
void gpio_init(unsigned);
void gpio_set_dir(unsigned,bool);
void gpio_pull_up(unsigned);
bool gpio_is_dir_out(unsigned);
bool gpio_get(unsigned);
