#pragma once
#include <pico/stdlib.h>
#include <hardware/pio.h>
#include <tusb.h>
#include "../../keycore/examples/sss44/boards/rp2350ss_fg16.h"

#define PICO_RP2350 1
constexpr bool GPIO_OUT=true;
extern FakePio pio;
#define pio1 (&pio)
void gpio_disable_pulls(unsigned);
void gpio_put(unsigned,bool);
void gpio_set_input_enabled(unsigned,bool);
void busy_wait_ms(unsigned);
void busy_wait_us_32(unsigned);
std::uint32_t time_us_32();
[[noreturn]] void panic(const char*);
using hid_report_type_t=std::uint8_t;
bool tud_disconnect();
