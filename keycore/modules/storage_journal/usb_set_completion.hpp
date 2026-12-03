#pragma once
#include <usb_save_completion.hpp>
namespace keycore {
// EP0のSET_REPORTを追跡する。ACK通知だけでは完全な受信とみなさない。
class UsbSetCompletion {
	enum class Stage { Idle, Data, Status, Ready };
	Stage stage_=Stage::Idle;
	UsbControlEpoch epoch_{};
	std::uint8_t interface_=0xff;
public:
	void reset(){ stage_=Stage::Idle; interface_=0xff; }
	void begin(UsbControlEpoch processed,UsbControlEpoch current,UsbControlRequest req){
		reset();
		if(!(processed==current) || req.type!=0x21 || req.request!=9 || req.value!=0x0300 || req.index>=0xff || req.length!=16){ return; }
		epoch_=processed; interface_=static_cast<std::uint8_t>(req.index); stage_=Stage::Data;
	}
	void transfer(UsbControlEpoch current,std::uint8_t endpoint,bool success,std::uint32_t bytes){
		if(endpoint!=0 && endpoint!=0x80){ return; }
		if(!(current==epoch_) || !success){ reset(); return; }
		if(stage_==Stage::Data && endpoint==0 && bytes==16){ stage_=Stage::Status; return; }
		if(stage_==Stage::Status && endpoint==0x80 && bytes==0){ stage_=Stage::Ready; return; }
		reset();
	}
	// HIDコールバックから一度だけ消費する。失敗した照合も再利用を許さない。
	bool consume(UsbControlEpoch current,std::uint8_t configInterface,std::size_t size){
		const bool ok=stage_==Stage::Ready && current==epoch_ && configInterface!=0xff && interface_==configInterface && size==16;
		reset(); return ok;
	}
};
}
