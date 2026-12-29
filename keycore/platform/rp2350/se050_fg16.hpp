#pragma once
#include "se050_bus.hpp"
#include <hardware/clocks.h>
#include <hardware/gpio.h>
#include <hardware/resets.h>
#include <hardware/structs/i2c.h>
#include <hardware/timer.h>

#if !KEYCORE_FG16 || !PICO_RP2350 || !PICO_RP2350A || !defined(__ARM_FEATURE_CMSE) || (__ARM_FEATURE_CMSE & 2)==0
#error SE050 evaluation requires secure RP2350 Arm compilation for FG16
#endif

namespace keycore {
// NXP SE050C1。ADDRは7 bit。外付け3.3 kΩとENAの10 kΩを使用する。
class Se050Fg16 {
	static constexpr unsigned Sda=20,Scl=21,Ena=16,Address=0x48;
	static constexpr std::uint32_t Control=I2C_IC_CON_MASTER_MODE_BITS | I2C_IC_CON_IC_SLAVE_DISABLE_BITS |
		I2C_IC_CON_IC_RESTART_EN_BITS | I2C_IC_CON_TX_EMPTY_CTRL_BITS |
		(I2C_IC_CON_SPEED_VALUE_FAST<<I2C_IC_CON_SPEED_LSB);
	static constexpr std::uint32_t Fault=I2C_IC_RAW_INTR_STAT_TX_ABRT_BITS | I2C_IC_RAW_INTR_STAT_RX_OVER_BITS |
		I2C_IC_RAW_INTR_STAT_TX_OVER_BITS | I2C_IC_RAW_INTR_STAT_RX_UNDER_BITS | I2C_IC_RAW_INTR_STAT_RESTART_DET_BITS;
	static void input(unsigned pin){ gpio_init(pin); gpio_disable_pulls(pin); }
	i2c_hw_t* const hw_=i2c0_hw;
	std::uint32_t hz_=0,low_=0,high_=0,hold_=0,spike_=0;
public:
	bool owner() const{ return get_core_num()==0 && !__get_current_exception(); }
	std::uint32_t us() const{ return time_us_32(); }
	void isolate(){
		reset_block_num(RESET_I2C0);
		input(Sda); input(Scl);
	}
	void powerDown(){ input(Ena); gpio_put(Ena,false); gpio_set_dir(Ena,GPIO_OUT); }
	void releaseEnable(){ gpio_set_dir(Ena,GPIO_IN); }
	bool powered() const{ return gpio_get(Ena); }
	bool linesHigh() const{ return gpio_get(Sda) && gpio_get(Scl); }
	void releaseReset(){ unreset_block_num(RESET_I2C0); }
	bool resetDone() const{ return (resets_hw->reset_done & RESETS_RESET_I2C0_BITS)!=0; }
	bool configure(){
		hz_=clock_get_hz(clk_sys);
		if(hz_<12000000 || hz_>150000000 || hw_->enable || hw_->enable_status){ return false; }
		// 100 kHz以下。固定SDKと同様にFSカウンタを使用し、DMA要求と割込みを無効にする。
		const auto period=(hz_+99999)/100000;
		low_=period*3/5; high_=period-low_;
		hold_=hz_*3/10000000+1;
		spike_=hz_/20000000;
		if(!spike_){ spike_=1; }
		hw_->con=Control; hw_->tar=Address; hw_->intr_mask=0; hw_->dma_cr=0;
		hw_->tx_tl=0; hw_->rx_tl=0;
		hw_->fs_scl_hcnt=high_; hw_->fs_scl_lcnt=low_;
		hw_->fs_spklen=spike_; hw_->sda_hold=hold_;
		(void)hw_->clr_intr;
		gpio_set_function(Sda,GPIO_FUNC_I2C); gpio_set_function(Scl,GPIO_FUNC_I2C);
		hw_->enable=1;
		return true;
	}
	bool active() const{ return hw_->enable_status==I2C_IC_ENABLE_STATUS_IC_EN_BITS; }
	bool configured() const{
		return powered() && resetDone() && active() && hw_->enable==1 && hw_->con==Control &&
			hw_->tar==Address && !hw_->intr_mask && !hw_->dma_cr && hw_->fs_scl_hcnt==high_ &&
			hw_->fs_scl_lcnt==low_ && hw_->fs_spklen==spike_ && hw_->sda_hold==hold_ &&
			clock_get_hz(clk_sys)==hz_ && gpio_get_function(Sda)==GPIO_FUNC_I2C && gpio_get_function(Scl)==GPIO_FUNC_I2C;
	}
	bool fault() const{ return hw_->raw_intr_stat&Fault; }
	bool stopped() const{ return hw_->raw_intr_stat&I2C_IC_RAW_INTR_STAT_STOP_DET_BITS; }
	bool idle() const{
		const auto s=hw_->status;
		return (s&I2C_IC_STATUS_TFE_BITS) && !(s&(I2C_IC_STATUS_ACTIVITY_BITS|I2C_IC_STATUS_MST_ACTIVITY_BITS));
	}
	bool available() const{ return hw_->status&I2C_IC_STATUS_RFNE_BITS; }
	bool writable() const{ return hw_->txflr<8 && (hw_->status&I2C_IC_STATUS_TFNF_BITS); }
	void command(bool read,std::uint8_t byte,bool last){
		hw_->data_cmd=(read?I2C_IC_DATA_CMD_CMD_BITS:byte)|(last?I2C_IC_DATA_CMD_STOP_BITS:0u);
	}
	std::uint8_t read(){ return static_cast<std::uint8_t>(hw_->data_cmd); }
	void acknowledgeStop(){ (void)hw_->clr_stop_det; }
};
}
