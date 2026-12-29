#include "auth_keyboard.hpp"
#include "pins.hpp"
#include <pio_half_duplex.hpp>
#include <tusb.h>

#if !KEYCORE_FG16_EVALUATION || !KEYCORE_FG16 || !PICO_RP2350 || !PICO_RP2350A || PICO_FLASH_SIZE_BYTES!=16777216
#error FG16 16 MiB Arm evaluation required
#endif
#if defined(PICO_DEFAULT_LED_PIN) || defined(PICO_SMPS_MODE_PIN) || defined(PICO_DEFAULT_UART) || defined(PICO_DEFAULT_WS2812_PIN) || defined(KEYCORE_PICO2_EVALUATION)
#error Unexpected pin or target configuration
#endif
extern "C" std::uint8_t ITF_HID_KB;
extern "C" std::uint32_t keycore_usb_generation(void);
namespace {
using namespace sss44;
static_assert(Vbus==PICO_VBUS_PIN,"FG16 power sense");
using Port=keycore::PioHalfDuplex;
Pins pins;
Port port(pio1,Data,0,1);
AuthKeyboard<Port>* board=nullptr;
std::uint8_t idle=0;
std::uint32_t last=0;
std::uint32_t now(){ return to_ms_since_boot(get_absolute_time()); }
bool online(){ return board && gpio_get(Vbus) && ITF_HID_KB!=0xff && tud_mounted() && !tud_suspended(); }
keycore::PresenceInput readLocal(){
	return board?board->input(now(),online(),keycore_usb_generation()):keycore::PresenceInput{};
}
}
extern "C" {
// 上流のFlash初期化やUSB接続より前に一度だけ呼ぶ。
bool keycore_fg16_setup(){
	if(board){ return false; }
	gpio_init(Vbus); gpio_disable_pulls(Vbus);
	busy_wait_ms(20);
	if(!gpio_get(Vbus)){ return false; }
	pins.init();
	if(!port.init(Baud)){ return false; }
	static AuthKeyboard<Port> input(port,time_us_32());
	if(!input.configure(readLocal)){ port.close(); return false; }
	board=&input;
	return true;
}
void keycore_keyboard_task(){
	if(!board || !gpio_get(Vbus)){
		keycore::blockPresenceConfiguration();
		tud_disconnect();
		port.close();
		panic("FG16 USB power lost");
	}
	const auto at=now(),generation=keycore_usb_generation();
	const bool connected=online();
	if(!board->valid(connected,generation)){ idle=0; }
	board->step(pins,at,connected,generation);
	if(!board->valid(online(),keycore_usb_generation()) || !tud_hid_n_ready(ITF_HID_KB)){ return; }
	if(!board->pending() && idle && at-last>=4u*idle){ board->retry(); }
	const auto* r=board->pending();
	if(r && tud_hid_n_keyboard_report(ITF_HID_KB,0,r->mods,r->keys.data())){ board->accepted(); last=at; }
}
bool tud_hid_set_idle_cb(std::uint8_t instance,std::uint8_t rate){
	if(instance!=ITF_HID_KB){ return true; }
	idle=rate; return true;
}
void tud_hid_report_failed_cb(std::uint8_t instance,hid_report_type_t,const std::uint8_t*,std::uint16_t){
	if(board && instance==ITF_HID_KB){ board->retry(); }
}
std::uint16_t keycore_keyboard_get(std::uint8_t* out,std::uint16_t size){
	if(!board || !out || size<8){ return 0; }
	const auto r=board->valid(online(),keycore_usb_generation())?board->current():keycore::Report{};
	out[0]=r.mods; out[1]=0;
	for(unsigned i=0;i<6;++i){ out[2+i]=r.keys[i]; }
	return 8;
}
void keycore_config_set(const std::uint8_t* data,std::uint16_t size){
	if(board){ board->set(data,size,online(),keycore_usb_generation()); }
}
std::uint16_t keycore_config_get(std::uint8_t* data,std::uint16_t size){
	return board?static_cast<std::uint16_t>(board->get(data,size,online(),keycore_usb_generation())):0;
}
}
