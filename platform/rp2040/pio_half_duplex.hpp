#pragma once
#include <hardware/pio.h>
#include <hardware/gpio.h>
#include <hardware/clocks.h>
#include "half_duplex.pio.h"
#include <cstddef>
#include <cstdint>
namespace keycore {
// RP2040の単線半二重。Lowのみ駆動し、Highはプルアップで生成する。
class PioHalfDuplex {
	PIO pio_;
	unsigned pin_, tx_, rx_;
	int txOffset_=-1, rxOffset_=-1;
	pio_sm_config txConfig_{}, rxConfig_{};
	std::size_t remaining_=0;
	bool initialized_=false, sending_=false;
	void releaseLine(){ pio_sm_set_enabled(pio_,tx_,false); pio_interrupt_clear(pio_,tx_); pio_sm_restart(pio_,tx_); pio_sm_set_consecutive_pindirs(pio_,tx_,pin_,1,false); }
	void receiveMode(){
		releaseLine(); pio_interrupt_clear(pio_,tx_); pio_interrupt_clear(pio_,4+rx_);
		pio_sm_init(pio_,rx_,static_cast<unsigned>(rxOffset_),&rxConfig_);
		pio_->fdebug=1u<<(PIO_FDEBUG_RXSTALL_LSB+rx_);
		pio_sm_set_enabled(pio_,rx_,true); sending_=false; remaining_=0;
	}
public:
	enum class ReadResult { Empty, Byte, Fault };
	PioHalfDuplex(PIO pio,unsigned pin,unsigned tx,unsigned rx):pio_(pio),pin_(pin),tx_(tx),rx_(rx){}
	PioHalfDuplex(const PioHalfDuplex&)=delete;
	PioHalfDuplex& operator=(const PioHalfDuplex&)=delete;
	~PioHalfDuplex(){ close(); }
	// 初期化・終了はコア0の単一所有者から呼び出す。SMと対応IRQフラグを専有する。
	bool init(unsigned baud){
		if(initialized_ || !pio_ || pin_>=30 || tx_>=4 || rx_>=4 || tx_==rx_ || !baud){ return false; }
		const float div=static_cast<float>(clock_get_hz(clk_sys))/(8.0f*baud);
		if(div<1.0f || div>=65536.0f || pio_sm_is_claimed(pio_,tx_) || pio_sm_is_claimed(pio_,rx_)){ return false; }
		if(!pio_can_add_program(pio_,&keycore_split_tx_program)){ return false; }
		txOffset_=pio_add_program(pio_,&keycore_split_tx_program); if(txOffset_<0){ return false; }
		if(!pio_can_add_program(pio_,&keycore_split_rx_program)){ pio_remove_program(pio_,&keycore_split_tx_program,txOffset_); txOffset_=-1; return false; }
		rxOffset_=pio_add_program(pio_,&keycore_split_rx_program); if(rxOffset_<0){ pio_remove_program(pio_,&keycore_split_tx_program,txOffset_); txOffset_=-1; return false; }
		pio_sm_claim(pio_,tx_); pio_sm_claim(pio_,rx_);
		txConfig_=keycore_split_tx_program_get_default_config(txOffset_); sm_config_set_out_pins(&txConfig_,pin_,1); sm_config_set_sideset_pins(&txConfig_,pin_); sm_config_set_out_shift(&txConfig_,true,false,32); sm_config_set_fifo_join(&txConfig_,PIO_FIFO_JOIN_TX); sm_config_set_clkdiv(&txConfig_,div);
		rxConfig_=keycore_split_rx_program_get_default_config(rxOffset_); sm_config_set_in_pins(&rxConfig_,pin_); sm_config_set_jmp_pin(&rxConfig_,pin_); sm_config_set_in_shift(&rxConfig_,true,false,32); sm_config_set_fifo_join(&rxConfig_,PIO_FIFO_JOIN_RX); sm_config_set_clkdiv(&rxConfig_,div);
		pio_sm_init(pio_,tx_,txOffset_,&txConfig_); releaseLine(); pio_sm_set_pins_with_mask(pio_,tx_,0,1u<<pin_);
		pio_gpio_init(pio_,pin_); gpio_pull_up(pin_); initialized_=true; receiveMode(); return true;
	}
	void close(){
		if(!initialized_){ return; }
		pio_sm_set_enabled(pio_,rx_,false); releaseLine(); pio_interrupt_clear(pio_,tx_); pio_interrupt_clear(pio_,4+rx_);
		gpio_init(pin_); gpio_set_dir(pin_,GPIO_IN); gpio_pull_up(pin_);
		pio_remove_program(pio_,&keycore_split_tx_program,txOffset_); pio_remove_program(pio_,&keycore_split_rx_program,rxOffset_); pio_sm_unclaim(pio_,tx_); pio_sm_unclaim(pio_,rx_); initialized_=false; sending_=false; remaining_=0;
	}
	// 呼び出し側でバスの送信権とターンアラウンド時間を保証する。
	bool beginTx(std::size_t count){
		if(!initialized_ || sending_ || !count || !gpio_get(pin_) || !pio_sm_is_rx_fifo_empty(pio_,rx_) || pio_interrupt_get(pio_,4+rx_) || (pio_->fdebug&(1u<<(PIO_FDEBUG_RXSTALL_LSB+rx_)))){ return false; }
		pio_sm_set_enabled(pio_,rx_,false); pio_interrupt_clear(pio_,tx_); pio_sm_init(pio_,tx_,txOffset_,&txConfig_); releaseLine(); pio_sm_set_enabled(pio_,tx_,true); remaining_=count; sending_=true; return true;
	}
	bool write(std::uint8_t v){
		if(!sending_ || !remaining_ || pio_sm_is_tx_fifo_full(pio_,tx_)){ return false; }
		--remaining_; std::uint32_t word=static_cast<std::uint8_t>(~v); if(!remaining_){ word|=0x100u; } pio_sm_put(pio_,tx_,word); return true;
	}
	// IRQは最終バイトのStop bitを完了した後だけセットされる。
	bool drained(){ if(!sending_ || remaining_ || !pio_interrupt_get(pio_,tx_)){ return false; } receiveMode(); return true; }
	void abort(){ if(initialized_){ receiveMode(); } }
	ReadResult read(std::uint8_t& out){
		if(!initialized_ || sending_){ return ReadResult::Empty; }
		if(pio_interrupt_get(pio_,4+rx_) || (pio_->fdebug&(1u<<(PIO_FDEBUG_RXSTALL_LSB+rx_)))){ receiveMode(); return ReadResult::Fault; }
		if(pio_sm_is_rx_fifo_empty(pio_,rx_)){ return ReadResult::Empty; }
		out=static_cast<std::uint8_t>(pio_sm_get(pio_,rx_)>>24); return ReadResult::Byte;
	}
};
}
