#include "peripheral_i2c.hpp"
#include <cassert>
using namespace keycore;
static i2c_inst_t bus;
static unsigned writes=0,reads=0;
static int writeResult=1,readResult=7;
static bool expired=false;
absolute_time_t make_timeout_time_us(std::uint64_t timeout){ assert(timeout==2000); return 12000; }
bool time_reached(absolute_time_t deadline){ assert(deadline==12000); return expired; }
int i2c_write_blocking_until(i2c_inst_t* p,std::uint8_t address,const std::uint8_t* reg,std::size_t size,bool nostop,absolute_time_t deadline){
	assert(p==&bus && address==0x68 && *reg==0 && size==1 && nostop && deadline==12000); ++writes; return writeResult;
}
int i2c_read_blocking_until(i2c_inst_t* p,std::uint8_t address,std::uint8_t*,std::size_t size,bool nostop,absolute_time_t deadline){
	assert(p==&bus && address==0x68 && size==7 && !nostop && deadline==12000); ++reads; return readResult;
}
int main(){
	std::uint8_t data[7]={};
	Rp2040PeripheralI2c ok(&bus);
	auto p=ok.port();
	assert(!p.readI2c(p.context,0x68,0,data,7,0));
	assert(!p.readI2c(p.context,0x68,0,data,7,2001));
	assert(writes==0 && reads==0);
	assert(p.readI2c(p.context,0x68,0,data,7,2000) && !ok.failed());
	assert(writes==1 && reads==1);
	writeResult=-1;
	assert(!p.readI2c(p.context,0x68,0,data,7,2000) && ok.failed());
	assert(writes==2 && reads==1);
	assert(!p.readI2c(p.context,0x68,0,data,7,2000) && writes==2);
	writeResult=1; readResult=6;
	Rp2040PeripheralI2c partial(&bus); p=partial.port();
	assert(!p.readI2c(p.context,0x68,0,data,7,2000) && partial.failed());
	readResult=7; expired=true;
	Rp2040PeripheralI2c late(&bus); p=late.port();
	assert(!p.readI2c(p.context,0x68,0,data,7,2000) && late.failed());
}
