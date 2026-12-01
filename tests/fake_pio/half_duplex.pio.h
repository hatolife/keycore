#pragma once
#include <hardware/pio.h>
constexpr pio_program_t keycore_split_tx_program{}, keycore_split_rx_program{};
inline pio_sm_config keycore_split_tx_program_get_default_config(unsigned){ return {}; }
inline pio_sm_config keycore_split_rx_program_get_default_config(unsigned){ return {}; }
