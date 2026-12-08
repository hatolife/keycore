#pragma once
#include <cstdint>
bool tud_mounted();
bool tud_suspended();
bool tud_hid_n_ready(std::uint8_t);
std::uint8_t tud_hid_n_get_protocol(std::uint8_t);
bool tud_hid_n_report(std::uint8_t,std::uint8_t,const void*,std::uint16_t);
bool tud_hid_n_keyboard_report(std::uint8_t,std::uint8_t,std::uint8_t,const std::uint8_t*);
bool tud_task_event_ready();
