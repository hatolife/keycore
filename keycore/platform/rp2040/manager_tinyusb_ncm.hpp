#pragma once
#include "manager_ncm_epoch.hpp"
#include <tusb.h>
#include <class/net/net_device.h>
extern "C" std::uint32_t keycore_usb_generation(void);
namespace keycore {
// 固定TinyUSBのNCMコールバックと同じcore0で使用する。reset/alternateはステージ済みドライバーからだけ呼ぶ。
class ManagerTinyUsbNcmLink {
	ManagerNcmEpoch epoch_;
	std::uint32_t authorized_=0;
	std::uint16_t length_=0;
public:
	void reset(){ authorized_=length_=0; epoch_.reset(); }
	void alternate(bool enabled){ authorized_=length_=0; epoch_.alternate(enabled); }
	ManagerNcmLinkState sample(){ return epoch_.sample(keycore_usb_generation(),tud_ready()); }
	bool canTransmit(std::uint16_t size){
		authorized_=length_=0; const auto state=sample();
		if(!state.ready || size<14 || size>1514 || !tud_network_can_xmit(size)){ return false; }
		authorized_=state.generation; length_=size; return true;
	}
	// TinyUSBは呼出し中にpbufをコピーする。許可とコピー間のUSB変化も拒否する。
	bool transmit(void* ref,std::uint16_t size){
		const auto state=sample(); const bool allowed=state.ready && authorized_ && authorized_==state.generation && ref && size==length_;
		authorized_=length_=0; if(!allowed){ return false; }
		tud_network_xmit(ref,size); return true;
	}
	void renew(){ if(sample().ready){ tud_network_recv_renew(); } }
};
}
