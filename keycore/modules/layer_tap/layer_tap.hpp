#pragma once
#include <tap_hold.hpp>
#include <layer.hpp>
namespace keycore {
inline Action layerTap(std::uint8_t usage,std::uint8_t layer){ auto a=key(usage); a.layer=layer; a.dual=true; return a; }
}
