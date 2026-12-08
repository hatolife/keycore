#include <pico/stdlib.h>
#include <cstdio>
#ifdef KEYCORE_RTC_EVALUATION
#include <peripheral_i2c.hpp>
using namespace keycore;
constexpr unsigned SdaPin=4, SclPin=5, Baud=100000;
// 独立評価専用の単調時計。製品の認証・鍵・OTP出力には接続しない。
std::uint64_t nowMs(void*){ return to_ms_since_boot(get_absolute_time()); }
void run(){
	i2c_init(i2c0,Baud);
	gpio_set_function(SdaPin,GPIO_FUNC_I2C); gpio_set_function(SclPin,GPIO_FUNC_I2C);
	Rp2040PeripheralI2c i2c(i2c0);
	Ds3231 rtc(i2c.port());
	while(true){
		const auto start=time_us_64();
		std::uint64_t utc=0, counter=0;
		const bool valid=rtc.readUtc(utc);
		const auto duration=time_us_64()-start;
		// RTC由来の模擬時刻との自己照合のみ。独立した時刻の正当性は検証できない。
		OathClock fixture;
		RtcClockGuard guard(fixture,rtc,nullptr,nowMs);
		const bool consistent=valid && fixture.synchronize(nowMs(nullptr),utc*1000,1000,true,true) && guard.readCounter(30,counter);
		std::printf("RTC valid=%u self_check=%u read_us=%llu bus_failed=%u\n",unsigned(valid),unsigned(consistent),static_cast<unsigned long long>(duration),unsigned(i2c.failed()));
		sleep_ms(1000);
	}
}
#else
void run(){
	while(true){ std::puts("Peripheral baseline"); sleep_ms(1000); }
}
#endif
int main(){ stdio_init_all(); run(); return 0; }
