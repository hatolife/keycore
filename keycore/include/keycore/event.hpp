#pragma once
#include <cstdint>
#include <cstddef>
namespace keycore {
struct Event { std::size_t key; bool down; std::uint32_t ms; bool cancel=false; };
struct Action { std::uint8_t usage=0, mods=0, layer=0; bool dual=false, transparent=false; };
inline Action key(std::uint8_t usage, std::uint8_t mods=0){ Action a; a.usage=usage; a.mods=mods; return a; }
inline Action transparent(){ Action a; a.transparent=true; return a; }
}
