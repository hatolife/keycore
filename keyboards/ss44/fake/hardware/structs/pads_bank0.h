#pragma once
#include <cstdint>
struct PadsBank { volatile std::uint32_t io[30]{}; };
extern PadsBank* const pads_bank0_hw;
