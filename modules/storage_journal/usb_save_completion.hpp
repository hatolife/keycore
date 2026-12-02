#pragma once
#include <cstddef>
#include <cstdint>
namespace keycore {
// IRQ側で観測したSETUP番号と接続世代。処理済みSETUPの番号とは区別する。
struct UsbControlEpoch { std::uint32_t generation, setup; };
inline bool operator==(UsbControlEpoch a,UsbControlEpoch b){ return a.generation==b.generation && a.setup==b.setup; }
struct UsbControlRequest { std::uint8_t type, request; std::uint16_t value, index, length; };
// EP0が64バイトの予約版Pico専用。実行許可は一度だけ消費する。
class UsbSaveCompletion {
	enum class Stage { Idle, Data, Status, Ready };
	Stage stage_=Stage::Idle;
	UsbControlEpoch epoch_{};
	std::uint32_t board_=0, token_=0;
	static std::uint32_t read32(const std::uint8_t* p){ std::uint32_t n=0; for(unsigned i=0;i<4;++i){ n|=static_cast<std::uint32_t>(p[i])<<(8*i); } return n; }
public:
	void reset(){ stage_=Stage::Idle; board_=token_=0; }
	// 処理中のSETUPとIRQ側の最新SETUPが一致し、保存予約の応答が完全な場合だけ追跡する。
	bool begin(UsbControlEpoch processed,UsbControlEpoch current,UsbControlRequest req,std::uint8_t configInterface,const std::uint8_t* response,std::size_t size,std::uint32_t board,std::uint32_t token){
		reset();
		if(!(processed==current) || configInterface==0xff || req.type!=0xa1 || req.request!=1 || req.value!=0x0300 || req.index!=configInterface || req.length!=16 || !response || size!=16 || !board || !token){ return false; }
		if(response[0]!=1 || (response[1]!=9 && response[1]!=10) || response[3]!=0 || read32(response+4)!=board || read32(response+8)!=token || read32(response+12)!=1){ return false; }
		epoch_=processed; board_=board; token_=token; stage_=Stage::Data; return true;
	}
	// 実際の転送結果を使用する。HIDのACK通知だけでは許可しない。
	void transfer(UsbControlEpoch current,std::uint8_t endpoint,bool success,std::uint32_t bytes){
		if(endpoint!=0 && endpoint!=0x80){ return; }
		if(!(current==epoch_) || !success){ reset(); return; }
		if(stage_==Stage::Data && endpoint==0x80 && bytes==16){ stage_=Stage::Status; return; }
		if(stage_==Stage::Status && endpoint==0 && bytes==0){ stage_=Stage::Ready; return; }
		reset();
	}
	// 外側タスクからのみ呼び、接続世代と新SETUPを再検査する。
	bool consume(UsbControlEpoch current,std::uint32_t board,std::uint32_t token){
		if(!(current==epoch_) || board!=board_ || token!=token_){ reset(); return false; }
		if(stage_!=Stage::Ready){ return false; }
		reset(); return true;
	}
};
}
