#pragma once
#include <cstddef>
#include <cstdint>
#include "../../auth/oath/clock.hpp"
namespace keycore {
// ボード側が排他・電源・期限を管理し、完全な転送だけを成功として返す。
struct PeripheralPort {
	void* context=nullptr;
	bool (*readI2c)(void*,std::uint8_t,std::uint8_t,std::uint8_t*,std::size_t,std::uint32_t)=nullptr;
	bool (*transferSpi)(void*,const std::uint8_t*,std::uint8_t*,std::size_t,std::uint32_t)=nullptr;
	bool (*readGpio)(void*,std::uint8_t,bool&)=nullptr;
};
// RP2040の専有GPIO・バス・追加電流をボード定義で検査する。
struct PeripheralResources {
	std::uint32_t pins=0;
	std::uint8_t buses=0; // bit0/1: I2C0/1、bit2/3: SPI0/1。
	std::uint32_t milliamps=0;
	bool claim(std::uint32_t gpioMask,std::uint8_t busMask,std::uint32_t current,std::uint32_t budget){
		if(!gpioMask || (gpioMask&0xc0000000u) || (busMask&0xf0u) || (pins&gpioMask) || (buses&busMask) || milliamps>budget || current>budget-milliamps){ return false; }
		pins|=gpioMask; buses|=busMask; milliamps+=current; return true;
	}
};
// DS3231の読み取り専用評価ドライバー。UTC・24時間形式・2000〜2099年に限定する。
class Ds3231 {
	PeripheralPort port_;
	static bool bcd(std::uint8_t value,unsigned max,unsigned& out){
		if((value&15)>9 || (value>>4)>9){ return false; }
		out=(value>>4)*10+(value&15); return out<=max;
	}
	static bool leap(unsigned year){ return year%4==0; }
	static unsigned days(unsigned year,unsigned month){
		const unsigned lengths[]={31,28,31,30,31,30,31,31,30,31,30,31};
		return lengths[month-1]+(month==2 && leap(year));
	}
	bool read(std::uint8_t reg,std::uint8_t* data,std::size_t size) const {
		return port_.readI2c && port_.readI2c(port_.context,0x68,reg,data,size,2000);
	}
public:
	explicit Ds3231(PeripheralPort port):port_(port){}
	bool readUtc(std::uint64_t& seconds) const {
		std::uint8_t status=0, data[7]={};
		if(!read(0x0f,&status,1) || (status&0x80) || !read(0,data,7) || !read(0x0f,&status,1) || (status&0x80)){ return false; }
		unsigned sec=0,min=0,hour=0,day=0,month=0,year=0;
		if(!bcd(data[0],59,sec) || !bcd(data[1],59,min) || !bcd(data[2],23,hour) || data[3]<1 || data[3]>7 || !bcd(data[4],31,day) || !bcd(data[5],12,month) || !bcd(data[6],99,year) || !month || !day){ return false; }
		year+=2000;
		if(day>days(year,month)){ return false; }
		std::uint64_t elapsed=10957; // 1970-01-01から2000-01-01までの日数。
		for(unsigned y=2000;y<year;++y){ elapsed+=365+leap(y); }
		for(unsigned m=1;m<month;++m){ elapsed+=days(year,m); }
		seconds=(elapsed+day-1)*86400+hour*3600+min*60+sec; return true;
	}
};
// RTCは既存の認証済み同期を補助するだけで、時刻同期・認証・有効期限を更新できない。
class RtcClockGuard {
	OathClock& clock_;
	const Ds3231& rtc_;
	void* context_;
	std::uint64_t (*nowMs_)(void*);
public:
	// 単調時計はOathClockの同期に使用したものと同一であること。
	RtcClockGuard(OathClock& clock,const Ds3231& rtc,void* context,std::uint64_t (*nowMs)(void*)):clock_(clock),rtc_(rtc),context_(context),nowMs_(nowMs){}
	bool readCounter(std::uint16_t period,std::uint64_t& counter){
		if(!nowMs_ || !period){ return false; }
		const auto start=nowMs_(context_);
		std::uint64_t before=0,after=0,rtcSeconds=0;
		std::uint32_t beforeError=0,afterError=0;
		if(!clock_.readMilliseconds(start,before,beforeError)){ return false; }
		if(!rtc_.readUtc(rtcSeconds)){ clock_.invalidate(); return false; }
		const auto end=nowMs_(context_);
		// 3回のI2C転送のほかに割込みや処理中断も含めて期限を検査する。
		if(end<start || end-start>10){ clock_.invalidate(); return false; }
		if(!clock_.readMilliseconds(end,after,afterError)){ return false; }
		if(before<beforeError || after>std::numeric_limits<std::uint64_t>::max()-afterError){ return false; }
		const auto earliest=before-beforeError, latest=after+afterError;
		const auto rtcMs=rtcSeconds*1000;
		// RTCの秒区間が認証済み時計の誤差範囲と重ならない場合は無効化する。
		if(rtcMs>latest || rtcMs+999<earliest){ clock_.invalidate(); return false; }
		const auto span=std::uint64_t(period)*1000;
		if(earliest/span!=latest/span){ return false; }
		counter=after/span; return true;
	}
};
}
