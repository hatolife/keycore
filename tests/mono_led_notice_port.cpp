#include <keycore/mono_led_notice.hpp>
#include <mono_led_notice_port.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
static MonoIoBank io;
static MonoPadsBank pads;
MonoIoBank* const io_bank0_hw=&io;
MonoPadsBank* const pads_bank0_hw=&pads;
static bool out,level,collision;
static unsigned initCount,putCount;
static constexpr unsigned Pin=25;
void gpio_init(unsigned pin){ CHECK(pin==Pin && !out); ++initCount; io.io[pin].ctrl=GPIO_FUNC_SIO; }
void gpio_disable_pulls(unsigned pin){ CHECK(pin==Pin && !out); pads.io[pin]&=~(PADS_BANK0_GPIO0_PUE_BITS|PADS_BANK0_GPIO0_PDE_BITS); }
void gpio_put(unsigned pin,bool high){ CHECK(pin==Pin); ++putCount; level=high; }
void gpio_set_dir(unsigned pin,bool value){ CHECK(pin==Pin && value && putCount==1 && level); out=value; }
bool gpio_is_dir_out(unsigned pin){ CHECK(pin==Pin); return out; }
bool conflict(unsigned pin){ CHECK(pin==Pin); return collision; }
void reset(){ io.io[Pin].ctrl=GPIO_FUNC_NULL; pads.io[Pin]=PADS_BANK0_GPIO0_PDE_BITS; out=level=collision=false; initCount=putCount=0; }
void run(){
	const MonoLedBoard board{Pin,false,MonoLedDrive::PushPull,1u<<Pin,0};
	ConfigNoticePolicy policy; policy.style=ConfigNoticeStyle::Mono;
	MonoLedNoticePort port(conflict);
	auto update=[&](MonoLedNotice<MonoLedNoticePort>& led){ return led.update(ConfigNotice::SessionWaiting,policy,0,false); };
	reset(); { MonoLedNotice<MonoLedNoticePort> led(port,board); CHECK(update(led) && out && !level && initCount==1 && putCount==2); CHECK(led.update(ConfigNotice::SessionWaiting,policy,300,false) && level); io.io[Pin].ctrl|=0x100u; CHECK(!update(led) && putCount==3); io.io[Pin].ctrl=GPIO_FUNC_SIO; CHECK(!update(led) && putCount==3); }
	reset(); { MonoLedNotice<MonoLedNoticePort> led(port,board); collision=true; CHECK(!update(led) && !initCount && !putCount); }
	reset(); { MonoLedNotice<MonoLedNoticePort> led(port,board); io.io[Pin].ctrl=GPIO_FUNC_SIO; CHECK(!update(led) && !initCount); }
	reset(); { MonoLedNotice<MonoLedNoticePort> led(port,board); out=true; CHECK(!update(led) && !initCount); }
	reset(); { MonoLedNotice<MonoLedNoticePort> led(port,board); CHECK(update(led)); pads.io[Pin]|=PADS_BANK0_GPIO0_OD_BITS; CHECK(!update(led) && putCount==2); }
	reset(); { MonoLedNotice<MonoLedNoticePort> led(port,board); CHECK(update(led)); collision=true; CHECK(!update(led) && putCount==2); }
	reset(); { MonoLedNoticePort invalid(nullptr); MonoLedNotice<MonoLedNoticePort> led(invalid,board); CHECK(!update(led) && !initCount); }
}
int main(){ run(); std::cout<<"mono LED RP2040 GPIO port PASS\n"; }
