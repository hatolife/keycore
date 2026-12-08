#pragma once
#include <cstdint>
struct MonoPadsBank { std::uint32_t io[30]; };
extern MonoPadsBank* const pads_bank0_hw;
