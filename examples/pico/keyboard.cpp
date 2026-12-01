#include <pico/stdlib.h>
#include <tusb.h>
#include <debounce.hpp>
#include <keyboard_hid.hpp>
#include <mod_tap.hpp>
#include <layer_tap.hpp>
using namespace keycore;
extern "C" uint8_t ITF_HID_KB;
namespace {
// Pico 1用の試験ボード定義。各GPIOとGNDの間にスイッチを接続する。
constexpr unsigned pins[]={2,3,4};
constexpr std::size_t count=sizeof(pins)/sizeof(pins[0]);
Action map[]={modTap(4,2),layerTap(5,1),key(6),transparent(),transparent(),key(7)};
Debounce debounce[count]{};
TapState states[count]{};
LayerMap layers(map,count,2);
Hid hid;
ReportQueue queue;
Action resolve(std::size_t i){ return layers.resolve(i); }
void emit(Action a,bool down){ layers.hold(a.layer,down); hid.apply(a,down); queue.push(hid.report()); }
TapHold<decltype(&resolve),decltype(&emit)> engine(states,count,175,resolve,emit);
}
extern "C" void keycore_keyboard_task(void){
	static bool initialized=false, connected=false;
	if(!initialized){ for(auto pin:pins){ gpio_init(pin); gpio_set_dir(pin,GPIO_IN); gpio_pull_up(pin); } initialized=true; }
	const auto now=to_ms_since_boot(get_absolute_time());
	for(std::size_t i=0;i<count;++i){ if(debounce[i].update(!gpio_get(pins[i]),now,5)){ engine.event({i,debounce[i].stable,now}); } }
	engine.tick(now);
	if(!tud_mounted() || tud_suspended() || ITF_HID_KB==0xff){ connected=false; return; }
	if(!connected){ queue.resync(); connected=true; }
	const auto* r=queue.front();
	if(r && tud_hid_n_ready(ITF_HID_KB) && tud_hid_n_keyboard_report(ITF_HID_KB,0,r->mods,r->keys.data())){ queue.pop(); }
}
