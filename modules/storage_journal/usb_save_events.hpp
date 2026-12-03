#pragma once
#include <usb_set_completion.hpp>
namespace keycore {
// IRQとタスクで共有する場合は、呼出し側が全操作を同一の短い割込み排他区間に置く。
class UsbSaveEvents {
	UsbControlEpoch current_{};
	UsbControlEpoch processed_{};
	UsbControlRequest request_{};
	UsbSaveCompletion completion_;
	UsbSetCompletion received_;
	bool processing_=false;
	std::uint32_t permitBoard_=0, permitToken_=0;
public:
	void revoke(){ permitBoard_=permitToken_=0; }
	bool permitted(std::uint32_t board,std::uint32_t token) const{ return board && token && board==permitBoard_ && token==permitToken_; }
	// キュー投入時の通信を観測する。別エンドポイントの通信は完了証拠も失効させる。
	void traffic(bool control){ revoke(); if(!control){ completion_.reset(); received_.reset(); processing_=false; } }
	// イベント投入前に採番する。キューにはその時点の値を保存する。
	UsbControlEpoch observe(bool setup,bool invalidate){
		if(invalidate || setup){ revoke(); }
		if(invalidate){ ++current_.generation; processing_=false; completion_.reset(); received_.reset(); }
		if(setup){ ++current_.setup; processing_=false; completion_.reset(); received_.reset(); }
		return current_;
	}
	// キューから取り出したSETUPの番号を使用し、後から到着したSETUPと混同しない。
	void setup(UsbControlEpoch stamp,UsbControlRequest request){
		revoke(); completion_.reset(); processing_=stamp==current_; processed_=stamp; request_=request;
		received_.begin(stamp,current_,request);
	}
	// GET_REPORTが生成した応答は現在処理中のSETUPにだけ関連付ける。
	bool response(std::uint8_t interfaceNumber,const std::uint8_t* data,std::size_t size,std::uint32_t board,std::uint32_t token){
		revoke();
		if(!processing_){ return false; }
		processing_=false;
		return completion_.begin(processed_,current_,request_,interfaceNumber,data,size,board,token);
	}
	void transfer(UsbControlEpoch stamp,std::uint8_t endpoint,bool success,std::uint32_t bytes){
		revoke();
		if(endpoint!=0 && endpoint!=0x80){ return; }
		if(!(stamp==current_)){ return; }
		completion_.transfer(stamp,endpoint,success,bytes);
		received_.transfer(stamp,endpoint,success,bytes);
	}
	bool consumeSet(std::uint8_t interfaceNumber,std::size_t size){ return received_.consume(current_,interfaceNumber,size); }
	bool consume(std::uint32_t board,std::uint32_t token){
		revoke();
		if(!completion_.consume(current_,board,token)){ return false; }
		permitBoard_=board; permitToken_=token; return true;
	}
};
}
