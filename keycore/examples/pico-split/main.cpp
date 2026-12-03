#include <pico/stdlib.h>
#include <pico/rand.h>
#include <pio_half_duplex.hpp>
#include <bus.hpp>
#include <debounce.hpp>
using namespace keycore;
// Pico 1単体試作。SS44のGP29とは分け、外部に露出するGPIO6を使用する。
constexpr unsigned LinkPin=6, KeyPin=2, Baud=38400;
constexpr std::size_t Keys=22;
void run(){
	gpio_init(PICO_DEFAULT_LED_PIN); gpio_set_dir(PICO_DEFAULT_LED_PIN,GPIO_OUT);
	PioHalfDuplex port(pio0,LinkPin,0,1);
	if(!port.init(Baud)){ return; }
#ifdef KEYCORE_SPLIT_MASTER
	SplitBusMaster<Keys,PioHalfDuplex> bus(port,0,12,2,8,24,60,get_rand_32());
	while(true){
		bus.step(to_ms_since_boot(get_absolute_time()),[](Event e){ if(e.key==0){ gpio_put(PICO_DEFAULT_LED_PIN,e.down); } });
		sleep_us(50);
	}
#else
	gpio_init(KeyPin); gpio_set_dir(KeyPin,GPIO_IN); gpio_pull_up(KeyPin);
	Debounce debounce; SplitFrame<Keys>::Keys keys{};
	SplitBusSlave<Keys,PioHalfDuplex> bus(port,2,12);
	while(true){
		const auto now=to_ms_since_boot(get_absolute_time());
		debounce.update(!gpio_get(KeyPin),now,5); keys[0]=debounce.stable; gpio_put(PICO_DEFAULT_LED_PIN,keys[0]);
		bus.step(now,keys); sleep_us(50);
	}
#endif
}
int main(){ run(); return 1; }
