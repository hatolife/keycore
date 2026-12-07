#pragma once
#include <keyboard_hid.hpp>
namespace keycore {
// Report Protocol用の修飾8bitとUsage 0x00〜0xdfのビットマップ。Boot Protocolは既存6KROを使用する。
using NkroReport=std::array<std::uint8_t,29>;
inline NkroReport nkroReport(const Hid& hid){
	NkroReport out{}; out[0]=hid.report().mods;
	for(unsigned usage=4;usage<0xe0;++usage){ if(hid.pressed(static_cast<std::uint8_t>(usage))){ out[1+usage/8]|=static_cast<std::uint8_t>(1u<<(usage%8)); } }
	return out;
}
// 既存Bootレポートを明示的な8バイトに変換する。構造体のパディングには依存しない。
inline std::array<std::uint8_t,8> bootKeyboardReport(const Hid& hid){
	const auto r=hid.report(); std::array<std::uint8_t,8> out{}; out[0]=r.mods;
	for(std::size_t i=0;i<r.keys.size();++i){ out[i+2]=r.keys[i]; }
	return out;
}
// Report IDなしのBoot対応キーボードインターフェース用記述子。LED出力は従来の1バイトを維持する。
constexpr std::uint8_t NkroReportDescriptor[]={
	0x05,0x01,0x09,0x06,0xa1,0x01,
	0x05,0x07,0x19,0xe0,0x29,0xe7,0x15,0x00,0x25,0x01,0x75,0x01,0x95,0x08,0x81,0x02,
	0x19,0x00,0x29,0xdf,0x75,0x01,0x95,0xe0,0x81,0x02,
	0x05,0x08,0x19,0x01,0x29,0x05,0x75,0x01,0x95,0x05,0x91,0x02,0x75,0x03,0x95,0x01,0x91,0x01,0xc0
};
enum class KeyboardProtocol : std::uint8_t { Boot=0, Report=1 };
struct KeyboardWireReport { NkroReport bytes{}; std::size_t size=0; };
// 同じスナップショットを現在のUSBプロトコルに対応する形式へ変換する。
inline KeyboardWireReport keyboardWireReport(const NkroReport& snapshot,KeyboardProtocol protocol){
	KeyboardWireReport out;
	if(protocol==KeyboardProtocol::Report){ out.bytes=snapshot; out.size=snapshot.size(); return out; }
	if(protocol!=KeyboardProtocol::Boot){ return out; }
	out.size=8; out.bytes[0]=snapshot[0]; std::size_t n=2;
	for(unsigned usage=4;usage<0xe0;++usage){
		if(!(snapshot[1+usage/8]&(1u<<(usage%8)))){ continue; }
		if(n==out.size){ for(std::size_t i=2;i<out.size;++i){ out.bytes[i]=1; } break; }
		out.bytes[n++]=static_cast<std::uint8_t>(usage);
	}
	return out;
}
// 送信待ち状態はNKRO形式で保持し、送信直前にUSB形式へ変換する。
class NkroReportQueue {
	std::array<NkroReport,32> q_{};
	std::size_t head_=0,size_=0;
	NkroReport last_{};
	KeyboardProtocol protocol_=KeyboardProtocol::Report;
	bool overflow_=false;
public:
	void push(const NkroReport& snapshot){
		if(snapshot==last_){ return; }
		last_=snapshot;
		if(size_==q_.size()){ head_=size_=0; overflow_=true; }
		q_[(head_+size_)%q_.size()]=snapshot; ++size_;
	}
	const NkroReport* front() const{ if(!size_){ return nullptr; } return &q_[head_]; }
	bool next(KeyboardWireReport& out) const{ out={}; if(!size_){ return false; } out=keyboardWireReport(q_[head_],protocol_); return out.size!=0; }
	void pop(){ if(size_){ head_=(head_+1)%q_.size(); --size_; } }
	void resync(){ head_=0; size_=1; q_[0]=last_; }
	// 切替前の未送信履歴を破棄し、最新の押下状態を新しい形式で再送する。
	bool select(KeyboardProtocol protocol){
		if(protocol!=KeyboardProtocol::Boot && protocol!=KeyboardProtocol::Report){ return false; }
		if(protocol!=protocol_){ protocol_=protocol; resync(); } return true;
	}
	KeyboardProtocol protocol() const{ return protocol_; }
	bool overflowed() const{ return overflow_; }
};
}
