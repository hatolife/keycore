#include <keycore/mono_led_notice.hpp>
#include <mono_led_notice_port.hpp>
#include <pico/stdlib.h>
using namespace keycore;
namespace {
// Pico非Wの評価用。GP25以外はすべて予約し、実製品の動的所有判定とは分離する。
constexpr MonoLedBoard board{25,true,MonoLedDrive::PushPull,1u<<25,0x3fffffffu & ~(1u<<25)};
bool conflict(unsigned pin){ return pin!=25; }
void run(){
	MonoLedNoticePort port(conflict);
	MonoLedNotice<MonoLedNoticePort> led(port,board);
	ConfigNoticePolicy policy; policy.style=ConfigNoticeStyle::Mono;
	const ConfigNotice states[]={ConfigNotice::SessionWaiting,ConfigNotice::SessionActive,ConfigNotice::SaveWaiting,ConfigNotice::Saving,ConfigNotice::Uncertain,ConfigNotice::None};
	while(true){
		const std::uint32_t now=to_ms_since_boot(get_absolute_time());
		const auto slot=(now/4000u)%7u;
		const ConfigNoticeFrame upper{4,4};
		if(slot==6){ led.update(ConfigNotice::SessionWaiting,policy,now,true,&upper); }
		else{ led.update(states[slot],policy,now,false); }
		sleep_ms(10);
	}
}
}
int main(){ run(); }
