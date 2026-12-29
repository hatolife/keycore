#include <pico/stdlib.h>
#include <pio_half_duplex.hpp>
#include "board.hpp"
#if defined(KEYCORE_SSS44_LEFT) == defined(KEYCORE_SSS44_RIGHT)
#error Select exactly one SSS44 side
#endif
#if !KEYCORE_FG16 || !PICO_RP2350 || !PICO_RP2350A || PICO_FLASH_SIZE_BYTES!=16777216 || defined(PICO_DEFAULT_LED_PIN) || defined(PICO_SMPS_MODE_PIN)
#error Unexpected FG16 platform
#endif
#ifdef KEYCORE_SSS44_LEFT
#include <tusb.h>
#include "keyboard.hpp"
#endif

namespace {
using namespace sss44;
static_assert(Vbus==PICO_VBUS_PIN,"VBUS pin");
using Port=keycore::PioHalfDuplex;
struct Pins {
	void init(){
		for(unsigned pin:Rows){ gpio_init(pin); gpio_disable_pulls(pin); gpio_put(pin,false); gpio_set_input_enabled(pin,false); }
		for(unsigned pin:Cols){ gpio_init(pin); gpio_pull_up(pin); }
	}
	void select(unsigned pin){ gpio_set_dir(pin,GPIO_OUT); busy_wait_us_32(8); }
	bool low(unsigned pin){ return !gpio_get(pin); }
	void release(unsigned pin){ gpio_set_dir(pin,GPIO_IN); }
};
#ifdef KEYCORE_SSS44_LEFT
Left<Port>* input;
bool changed=false;
std::uint8_t idle=0;
std::uint32_t last=0;
#endif
}

#ifdef KEYCORE_SSS44_LEFT
extern "C" {
void tud_mount_cb(){ changed=true; idle=0; }
void tud_umount_cb(){ changed=true; }
void tud_suspend_cb(bool){ changed=true; }
void tud_resume_cb(){ changed=true; }
void tud_hid_set_report_cb(uint8_t,uint8_t,hid_report_type_t,uint8_t const*,uint16_t){}
bool tud_hid_set_idle_cb(uint8_t instance,uint8_t rate){ if(instance){ return false; } idle=rate; return true; }
void tud_hid_report_failed_cb(uint8_t,hid_report_type_t,const uint8_t*,uint16_t){ input->retry(); }
uint16_t tud_hid_get_report_cb(uint8_t instance,uint8_t id,hid_report_type_t type,uint8_t* out,uint16_t size){
	if(instance || id || type!=HID_REPORT_TYPE_INPUT || !out || size<8){ return 0; }
	const auto r=changed?keycore::Report{}:input->current();
	out[0]=r.mods; out[1]=0;
	for(unsigned i=0;i<6;++i){ out[2+i]=r.keys[i]; }
	return 8;
}
}
#endif

int main(){
	gpio_init(Vbus); gpio_disable_pulls(Vbus);
	busy_wait_ms(20);
#ifdef KEYCORE_SSS44_LEFT
	constexpr bool powered=true;
#else
	constexpr bool powered=false;
#endif
	if(gpio_get(Vbus)!=powered){ return 1; }
	Pins pins; pins.init();
	static Scanner scan;
	static Port port(pio1,Data,0,1);
	if(!port.init(Baud)){ return 1; }
#ifdef KEYCORE_SSS44_LEFT
	static Left<Port> board(port,time_us_32());
	input=&board;
	if(!tusb_init()){ port.close(); return 1; }
	bool online=false;
#else
	static Right<Port> board(port);
#endif
	while(gpio_get(Vbus)==powered){
#ifdef KEYCORE_SSS44_LEFT
		tud_task_ext(0,false);
#endif
		const auto now=to_ms_since_boot(get_absolute_time());
		scan.scan(pins,now);
#ifdef KEYCORE_SSS44_LEFT
		if(changed || online!=tud_ready()){
			online=tud_ready(); changed=false; board.usb(online,now);
		}
#endif
		board.step(now,scan);
#ifdef KEYCORE_SSS44_LEFT
		if(online && tud_hid_ready()){
			if(!board.pending() && idle && now-last>=4u*idle){ board.retry(); }
			const auto* r=board.pending();
			if(r && tud_hid_keyboard_report(0,r->mods,r->keys.data())){ board.accepted(); last=now; }
		}
#endif
		busy_wait_us_32(150);
	}
	// VBUS条件の変化時は停止し、配線を確認してから再起動する。
#ifdef KEYCORE_SSS44_LEFT
	tud_disconnect();
#endif
	port.close();
	return 1;
}
