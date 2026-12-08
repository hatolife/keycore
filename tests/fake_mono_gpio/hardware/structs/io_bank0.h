#pragma once
#include <cstdint>
struct MonoIoBank { struct { std::uint32_t ctrl; } io[30]; };
extern MonoIoBank* const io_bank0_hw;
