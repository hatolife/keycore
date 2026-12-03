#pragma once
#include <cstdint>
struct usb_hw_t { volatile std::uint32_t ints=0, sie_status=0, buf_status=0; };
extern usb_hw_t* const usb_hw;
