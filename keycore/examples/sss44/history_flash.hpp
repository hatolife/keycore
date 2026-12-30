#pragma once
#include "history_mapping.hpp"
#include <history_reserved_service.hpp>

namespace sss44 {
// 0128の評価専用。実際の区画と一致する証拠が必要。0126・0127の予約領域は使用できない。
// Flash先頭からのオフセット。4 MiB境界の直前と末尾の各8 KiBには触れない。
struct HistoryLayout {
	static constexpr std::size_t Size=0x1000000,Begin=0x400000,Bank=20480,End=Begin+2*Bank+8192;
	static constexpr std::size_t Sector=4096,Page=256;
	std::uint32_t board=0,jedec=0,capacity=0,firmwareEnd=0,authStart=0,authEnd=0;
	std::uint32_t settingsStart=0,settingsEnd=0,lastPage=0;
	bool secureWrite=false,nonsecureDenied=false,bootloaderDenied=false;
	// 0093の非実行の転送用一時領域。起動バンクや実在の区画とみなさない。
	std::uint32_t stagingStart=0,stagingEnd=0;
	bool isolatedStaging=false;
	bool valid() const{
		return board==AuthBoardId && jedec==0xef4018 && capacity==Size &&
			firmwareEnd && firmwareEnd<=0x100000 && authStart==0x102000 && authEnd==0x3fe000 &&
			settingsStart==Begin && settingsEnd==End && lastPage==Size-Page &&
			secureWrite && nonsecureDenied && bootloaderDenied && isolatedStaging &&
			stagingStart>=End && !(stagingStart%Sector) && stagingStart<stagingEnd &&
			stagingEnd<=Size-8192 && stagingEnd-stagingStart==0x100000;
	}
	bool layouts(keycore::FlashLayout& legacy,keycore::FlashLayout& target) const{
		legacy={}; target={};
		if(!valid()){ return false; }
		const keycore::FlashRegion fw{0,0x100000},auth{0x100000,authEnd},marker{0x100000,authStart};
		legacy={Size,Sector,Page,{{End-8192,End-4096},{End-4096,End}},fw,auth,marker};
		target={Size,Sector,Page,{{Begin,Begin+Bank},{Begin+Bank,Begin+2*Bank}},fw,auth,marker};
		return legacy.valid(Size,Sector) && target.valid(Size,Bank);
	}
	static constexpr keycore::HistoryCapacityGeometry geometry(){
		return {HistoryMapping::Codec::ImageBytes,64,32,Page,Sector,2*Bank};
	}
};

// 各段階で排他と配置を再取得する。書込み時にはさらに、ボード側で停止区間直前の許可を検査する。
// Deviceは共有mutex、認証側の未確定書込み、core 1、DMA、IRQ、XIPを扱う信頼済みのポートに限定する。
template<class Device> class HistoryFlash {
	using Layout=HistoryLayout;
	using Enter=keycore::FlashEnter;
	Device& device_;
	bool acquired_=false,writing_=false,used_=false,fault_=false;
	std::uint32_t firmwareEnd_=0,stagingStart_=0;
	bool observe(Layout& e){
		if(!acquired_ || fault_){ return false; }
		// 再試行で一時的な証拠不足を空の保存先と取り違えない。FW末尾と一時領域も一定とする。
		if(!onCore0() || !device_.evidence(e) || !e.valid() ||
			(firmwareEnd_ && (firmwareEnd_!=e.firmwareEnd || stagingStart_!=e.stagingStart))){ fault_=true; return false; }
		firmwareEnd_=e.firmwareEnd; stagingStart_=e.stagingStart;
		return true;
	}
	bool write(std::size_t addr,std::size_t length){
		Layout e;
		if(!writing_ || used_ || addr<Layout::Begin || addr>=Layout::End-8192 || addr%length ||
			length>Layout::End-8192-addr || !observe(e)){ return false; }
		used_=true;
		return true;
	}
public:
	explicit HistoryFlash(Device& device):device_(device){}
	HistoryFlash(const HistoryFlash&)=delete;
	HistoryFlash& operator=(const HistoryFlash&)=delete;
	bool onCore0() const{ return device_.onCore0(); }
	Enter enter(){
		if(acquired_ || fault_ || !onCore0()){ return Enter::Fault; }
		const auto r=device_.enter();
		if(r==Enter::Acquired){ acquired_=true; used_=false; }
		if(r==Enter::Fault){ fault_=true; }
		return r;
	}
	bool leave(){
		if(!acquired_){ return false; }
		acquired_=false;
		if(!device_.leave()){ fault_=true; }
		return !fault_;
	}
	bool faulted() const{ return fault_; }
	bool finalLayout(const Layout& e) const{
		return acquired_ && writing_ && used_ && !fault_ && e.valid() &&
			e.firmwareEnd==firmwareEnd_ && e.stagingStart==stagingStart_;
	}
	void enableStep(bool write){ writing_=write; }
	std::size_t capacity(){ Layout e; return observe(e)?e.capacity:0; }
	bool layouts(keycore::FlashLayout& old,keycore::FlashLayout& next){
		Layout e;
		return observe(e) && e.layouts(old,next);
	}
	bool read(std::size_t addr,std::uint8_t* out,std::size_t n){
		Layout e;
		const bool ok=out && n && addr>=Layout::Begin && addr<Layout::End && n<=Layout::End-addr &&
			n<=Layout::Sector-addr%Layout::Sector && observe(e) && device_.read(addr,out,n);
		// 読取りの一時障害を空の領域として扱わせない。
		if(!ok){ fault_=true; }
		return ok;
	}
	bool erase(std::size_t addr,std::size_t n){
		return n==Layout::Sector && write(addr,n) && device_.erase(addr,n);
	}
	bool program(std::size_t addr,const std::uint8_t* bytes,std::size_t n){
		return bytes && n==Layout::Page && write(addr,n) && device_.program(addr,bytes,n);
	}
};
}
