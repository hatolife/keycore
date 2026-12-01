#pragma once
#include <cstdint>
#include <deque>
#include <array>
struct FakeW1c { unsigned value=0; FakeW1c& operator=(unsigned mask){ value&=~mask; return *this; } operator unsigned() const{ return value; } };
struct FakePio { FakeW1c fdebug; std::array<bool,4> claimed{},enabled{}; std::array<bool,8> irq{}; std::array<std::deque<std::uint32_t>,4> fifo; bool line=true, pinOutput=false, txFull=false; unsigned programs=0; };
using PIO=FakePio*;
struct pio_program_t{}; struct pio_sm_config{};
constexpr unsigned PIO_FDEBUG_RXSTALL_LSB=0, PIO_FIFO_JOIN_TX=1, PIO_FIFO_JOIN_RX=2;
inline bool pio_sm_is_claimed(PIO p,unsigned s){ return p->claimed[s]; }
inline void pio_sm_claim(PIO p,unsigned s){ p->claimed[s]=true; }
inline void pio_sm_unclaim(PIO p,unsigned s){ p->claimed[s]=false; }
inline bool pio_can_add_program(PIO p,const pio_program_t*){ return p->programs<2; }
inline int pio_add_program(PIO p,const pio_program_t*){ return static_cast<int>(p->programs++); }
inline void pio_remove_program(PIO p,const pio_program_t*,unsigned){ --p->programs; }
inline void pio_sm_set_enabled(PIO p,unsigned s,bool v){ p->enabled[s]=v; }
inline void pio_sm_restart(PIO,unsigned){}
inline int pio_sm_set_consecutive_pindirs(PIO p,unsigned,unsigned,unsigned,bool v){ p->pinOutput=v; return 0; }
inline int pio_sm_init(PIO p,unsigned s,unsigned,const pio_sm_config*){ p->fifo[s].clear(); p->enabled[s]=false; return 0; }
inline void pio_sm_set_pins_with_mask(PIO,unsigned,unsigned,unsigned){}
inline void pio_gpio_init(PIO,unsigned){}
inline bool pio_interrupt_get(PIO p,unsigned n){ return p->irq[n]; }
inline void pio_interrupt_clear(PIO p,unsigned n){ p->irq[n]=false; }
inline bool pio_sm_is_rx_fifo_empty(PIO p,unsigned s){ return p->fifo[s].empty(); }
inline bool pio_sm_is_tx_fifo_full(PIO p,unsigned){ return p->txFull; }
inline void pio_sm_put(PIO p,unsigned s,std::uint32_t v){ p->fifo[s].push_back(v); }
inline std::uint32_t pio_sm_get(PIO p,unsigned s){ auto v=p->fifo[s].front(); p->fifo[s].pop_front(); return v; }
inline void sm_config_set_out_pins(pio_sm_config*,unsigned,unsigned){}
inline void sm_config_set_sideset_pins(pio_sm_config*,unsigned){}
inline void sm_config_set_out_shift(pio_sm_config*,bool,bool,unsigned){}
inline void sm_config_set_fifo_join(pio_sm_config*,unsigned){}
inline void sm_config_set_clkdiv(pio_sm_config*,float){}
inline void sm_config_set_in_pins(pio_sm_config*,unsigned){}
inline void sm_config_set_jmp_pin(pio_sm_config*,unsigned){}
inline void sm_config_set_in_shift(pio_sm_config*,bool,bool,unsigned){}
