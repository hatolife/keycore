#pragma once
#include <tap_hold.hpp>
namespace keycore {
inline Action modTap(std::uint8_t usage,std::uint8_t mods){ auto a=key(usage,mods); a.dual=true; return a; }
}
