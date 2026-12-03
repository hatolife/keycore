#pragma once
#include <cstdint>
std::uint32_t save_and_disable_interrupts();
void restore_interrupts(std::uint32_t);
