#pragma once
#include <usb_save_completion.hpp>
namespace keycore {
// IRQとタスクで共有する場合は、呼出し側が全操作を同一の短い割込み排他区間に置く。
class UsbSaveEvents {
	UsbControlEpoch current_{};
	UsbControlEpoch processed_{};
	UsbControlRequest request_{};
	UsbSaveCompletion completion_;
	bool processing_=false;
public:
	// イベント投入前に採番する。キューにはその時点の値を保存する。
	UsbControlEpoch observe(bool setup,bool invalidate){
		if(invalidate){ ++current_.generation; processing_=false; completion_.reset(); }
		if(setup){ ++current_.setup; processing_=false; completion_.reset(); }
		return current_;
	}
	// キューから取り出したSETUPの番号を使用し、後から到着したSETUPと混同しない。
	void setup(UsbControlEpoch stamp,UsbControlRequest request){
		completion_.reset(); processing_=stamp==current_; processed_=stamp; request_=request;
	}
	// GET_REPORTが生成した応答は現在処理中のSETUPにだけ関連付ける。
	bool response(std::uint8_t interfaceNumber,const std::uint8_t* data,std::size_t size,std::uint32_t board,std::uint32_t token){
		if(!processing_){ return false; }
		processing_=false;
		return completion_.begin(processed_,current_,request_,interfaceNumber,data,size,board,token);
	}
	void transfer(UsbControlEpoch stamp,std::uint8_t endpoint,bool success,std::uint32_t bytes){
		if(endpoint!=0 && endpoint!=0x80){ return; }
		if(!(stamp==current_)){ return; }
		completion_.transfer(stamp,endpoint,success,bytes);
	}
	bool consume(std::uint32_t board,std::uint32_t token){ return completion_.consume(current_,board,token); }
};
}
