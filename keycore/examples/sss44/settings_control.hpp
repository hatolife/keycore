#pragma once
#include <usb_set_completion.hpp>

namespace sss44 {
// EP0の割込み側で記録した世代とSETUP番号を使う。転送開始やHID要求の受理だけでは進めない。
class SettingsControl {
	using Epoch=keycore::UsbControlEpoch;
	using Word=std::uint32_t;
	using Byte=std::uint8_t;
	enum class Phase { Idle, Set, Get, Reply, Claimed };
	const Byte interface_;
	const Word board_;
	keycore::UsbSetCompletion set_;
	keycore::UsbSaveCompletion get_;
	Epoch epoch_{};
	Word token_=0;
	Phase phase_=Phase::Idle;
	keycore::UsbControlRequest request_{};
public:
	SettingsControl(Byte interfaceNumber,Word board):interface_(interfaceNumber),board_(board){}
	SettingsControl(const SettingsControl&)=delete;
	SettingsControl& operator=(const SettingsControl&)=delete;
	void reset(){ phase_=Phase::Idle; set_.reset(); get_.reset(); token_=0; }
	// 設定以外を含む各SETUPで古い完了を失効させる。番号の周回時は新しい接続世代を要求する。
	void setup(Epoch processed,Epoch current,keycore::UsbControlRequest request){
		reset();
		if(!(processed==current) || !current.generation || !current.setup ||
			(epoch_.generation==current.generation && current.setup<=epoch_.setup)){ return; }
		epoch_=current;
		if(interface_==0xff || request.index!=interface_ || request.value!=0x0300 || request.length!=16){ return; }
		if(request.type==0x21 && request.request==9){
			set_.begin(processed,current,request);
			phase_=Phase::Set;
		}else if(request.type==0xa1 && request.request==1){
			request_=request; phase_=Phase::Get;
		}
	}
	void transfer(Epoch current,Byte endpoint,bool success,Word bytes){
		if(endpoint!=0 && endpoint!=0x80){ return; }
		if(!(epoch_==current) || !success){ reset(); return; }
		if(phase_==Phase::Set){ set_.transfer(current,endpoint,true,bytes); }
		else if(phase_==Phase::Reply){ get_.transfer(current,endpoint,true,bytes); }
		else{ reset(); }
	}
	bool receive(Epoch current,std::size_t n){
		const bool ok=phase_==Phase::Set && set_.consume(current,interface_,n);
		reset(); return ok;
	}
	bool sending(Epoch current) const{ return phase_==Phase::Get && epoch_==current; }
	// Pendingの応答だけを追跡し、状態照会の結果や直前の異なる予約からは進めない。
	void reply(Epoch current,const Byte* data,std::size_t n,Word receipt){
		if(!sending(current) || !get_.begin(epoch_,current,request_,interface_,data,n,board_,receipt)){
			reset(); return;
		}
		phase_=Phase::Reply; token_=receipt;
	}
	bool claim(Epoch current,Word receipt){
		if(phase_!=Phase::Reply){ return false; }
		if(!receipt || token_!=receipt || !(epoch_==current)){ reset(); return false; }
		if(!get_.consume(current,board_,receipt)){ return false; }
		phase_=Phase::Claimed;
		return true;
	}
	bool claimed(Epoch current,Word receipt) const{
		return phase_==Phase::Claimed && receipt && token_==receipt && epoch_==current;
	}
};
}
