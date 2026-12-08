#pragma once
#include "hid_output.hpp"
namespace keycore {
// IRQとUSBタスク間で転送受付・キュー投入・実完了を照合する。呼出し側で短い割込み排他を行う。
class OathUsbTransfer {
	std::uint64_t serial_=0,ticket_=0,generation_=1;
	std::uint8_t endpoint_=0;
	std::size_t size_=0;
	bool stamped_=false,rejected_=false;
	OathHidCompletion result_=OathHidCompletion::Pending;
public:
	bool idle() const{ return !ticket_; }
	std::uint64_t generation() const{ return generation_; }
	// 世代上限では0に固定し、旧世代の再利用を永久に拒否する。
	static constexpr std::uint64_t nextGeneration(std::uint64_t g){ if(!g || g==UINT64_MAX){ return 0; } return g+1; }
	void invalidateSession(){ generation_=nextGeneration(generation_); invalidate(); }
	void invalidate(){ ticket_=0; endpoint_=0; size_=0; stamped_=rejected_=false; result_=OathHidCompletion::Pending; }
	std::uint64_t arm(std::uint8_t endpoint,std::size_t size){
		if(!generation_ || !idle() || serial_==UINT64_MAX || endpoint<=0x80 || endpoint>0x8f || (size!=8 && size!=29)){ return 0; }
		endpoint_=endpoint; size_=size; ticket_=++serial_; return ticket_;
	}
	// キュー投入時の番号をイベントに保持する。後から現在の番号を読み直してはならない。
	std::uint64_t stamp(std::uint8_t endpoint){
		if(!ticket_ || stamped_ || endpoint!=endpoint_){ return 0; }
		stamped_=true; return ticket_;
	}
	void transfer(std::uint64_t ticket,std::uint8_t endpoint,bool success,std::uint32_t bytes){
		if(!ticket || ticket!=ticket_ || !stamped_ || endpoint!=endpoint_ || result_!=OathHidCompletion::Pending){ return; }
		if(success && !rejected_ && bytes==size_){ result_=OathHidCompletion::Delivered; }else{ result_=OathHidCompletion::Failed; }
	}
	// 受付失敗でも既に完了イベントが投入された場合は、実転送を排出するまで番号を保持する。
	bool reject(std::uint64_t ticket){
		if(!ticket || ticket!=ticket_){ return false; }
		if(stamped_){ rejected_=true; if(result_==OathHidCompletion::Delivered){ result_=OathHidCompletion::Failed; } return false; }
		invalidate(); return true;
	}
	OathHidCompletion completion(std::uint64_t ticket){
		if(!ticket || ticket!=ticket_){ return OathHidCompletion::Failed; }
		const auto result=result_; if(result!=OathHidCompletion::Pending){ invalidate(); } return result;
	}
};
}
