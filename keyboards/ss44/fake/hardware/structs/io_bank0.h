#pragma once
#include <cstdint>
struct IoBank { struct { volatile std::uint32_t ctrl=31; } io[30]; };
extern IoBank* const io_bank0_hw;
