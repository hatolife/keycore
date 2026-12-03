#include "config_gpio_pico.hpp"
#include <cstdlib>
#include <iostream>
using namespace ss44;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
static IoBank io;
static PadsBank pads;
IoBank* const io_bank0_hw=&io;
PadsBank* const pads_bank0_hw=&pads;
static bool compatible=true, out=false, high=true;
static unsigned initialized=0, reads=0;
extern "C" bool keycore_ss44_led_compatible(void){ return compatible; }
void gpio_init(unsigned pin){ CHECK(pin==8 && !out); ++initialized; io.io[pin].ctrl=GPIO_FUNC_SIO; pads.io[pin]=PADS_BANK0_GPIO0_IE_BITS; }
void gpio_set_dir(unsigned pin,bool value){ CHECK(pin==8 && !value); out=value; }
void gpio_pull_up(unsigned pin){ CHECK(pin==8); pads.io[pin]|=PADS_BANK0_GPIO0_PUE_BITS; pads.io[pin]&=~PADS_BANK0_GPIO0_PDE_BITS; }
bool gpio_is_dir_out(unsigned pin){ CHECK(pin==8); return out; }
bool gpio_get(unsigned pin){ CHECK(pin==8); ++reads; return high; }
void reset(){ io.io[8].ctrl=GPIO_FUNC_NULL; pads.io[8]=0; out=false; high=true; compatible=true; initialized=reads=0; }
void testPin(){
	using State=ConfigPinState; ConfigGpioPort port;
	reset(); compatible=false; ConfigGpio<ConfigGpioPort> a(port); CHECK(a.sample()==State::Unavailable && !initialized && !reads);
	reset(); io.io[8].ctrl=GPIO_FUNC_SIO; ConfigGpio<ConfigGpioPort> b(port); CHECK(b.sample()==State::Unavailable && !initialized && !reads);
	reset(); out=true; ConfigGpio<ConfigGpioPort> c(port); CHECK(c.sample()==State::Unavailable && !initialized && !reads);
	reset(); ConfigGpio<ConfigGpioPort> d(port); CHECK(d.sample()==State::Released && initialized==1 && reads==1); high=false; CHECK(d.sample()==State::Pressed);
	io.io[8].ctrl|=0x100u; CHECK(d.sample()==State::Unavailable && reads==2); io.io[8].ctrl=GPIO_FUNC_SIO; CHECK(d.sample()==State::Unavailable && initialized==1);
	reset(); ConfigGpio<ConfigGpioPort> e(port); CHECK(e.sample()==State::Released); pads.io[8]|=PADS_BANK0_GPIO0_PDE_BITS; CHECK(e.sample()==State::Unavailable && reads==1);
	reset(); ConfigGpio<ConfigGpioPort> f(port); CHECK(f.sample()==State::Released); pads.io[8]&=~PADS_BANK0_GPIO0_IE_BITS; CHECK(f.sample()==State::Unavailable && reads==1);
	reset(); ConfigGpio<ConfigGpioPort> g(port); CHECK(g.sample()==State::Released); out=true; CHECK(g.sample()==State::Unavailable && reads==1);
	reset(); ConfigGpio<ConfigGpioPort> h(port); CHECK(h.sample()==State::Released); compatible=false; CHECK(h.sample()==State::Unavailable && reads==1);
}
int main(){ testPin(); std::cout<<"SS44 GPIO adapter PASS\n"; }
