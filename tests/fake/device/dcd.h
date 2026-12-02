#pragma once
#include <cstdint>
enum { DCD_EVENT_BUS_RESET=1, DCD_EVENT_UNPLUGGED=2, DCD_EVENT_SOF=3, DCD_EVENT_SUSPEND=4, DCD_EVENT_RESUME=5 };
extern "C" void tud_event_hook_cb(std::uint8_t,std::uint32_t,bool);
extern "C" void tud_mount_cb(void);
extern "C" void tud_umount_cb(void);
extern "C" void tud_suspend_cb(bool);
extern "C" void tud_resume_cb(void);
