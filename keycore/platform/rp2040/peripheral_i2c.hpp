#pragma once
#include <hardware/i2c.h>
#include <pico/time.h>
#include "../../modules/peripheral/peripheral.hpp"
namespace keycore {
// 初期化済みの専有I2Cを単一タスクから使用する。失敗後はボード側で復旧するまで再使用しない。
class Rp2040PeripheralI2c {
	i2c_inst_t* bus_;
	bool failed_=false;
	static bool read(void* context,std::uint8_t address,std::uint8_t reg,std::uint8_t* data,std::size_t size,std::uint32_t timeout){
		auto& self=*static_cast<Rp2040PeripheralI2c*>(context);
		if(!self.bus_ || self.failed_ || !data || !size || size>32 || address<8 || address>0x77 || !timeout || timeout>2000){ return false; }
		const auto deadline=make_timeout_time_us(timeout);
		if(i2c_write_blocking_until(self.bus_,address,&reg,1,true,deadline)!=1 || i2c_read_blocking_until(self.bus_,address,data,size,false,deadline)!=static_cast<int>(size) || time_reached(deadline)){
			self.failed_=true; return false;
		}
		return true;
	}
public:
	explicit Rp2040PeripheralI2c(i2c_inst_t* bus):bus_(bus){}
	Rp2040PeripheralI2c(const Rp2040PeripheralI2c&)=delete;
	Rp2040PeripheralI2c& operator=(const Rp2040PeripheralI2c&)=delete;
	PeripheralPort port(){ PeripheralPort result; result.context=this; result.readI2c=read; return result; }
	bool failed() const { return failed_; }
};
}
