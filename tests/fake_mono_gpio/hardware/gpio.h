#pragma once
constexpr unsigned GPIO_FUNC_NULL=31,GPIO_FUNC_SIO=5;
constexpr bool GPIO_OUT=true;
void gpio_init(unsigned pin);
void gpio_disable_pulls(unsigned pin);
void gpio_put(unsigned pin,bool high);
void gpio_set_dir(unsigned pin,bool out);
bool gpio_is_dir_out(unsigned pin);
