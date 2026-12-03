#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
namespace keycore {
struct ManagerNcmLinkState { std::uint32_t generation=0; bool ready=false; };
// TinyUSBの受信コールバックと外側lwIPタスクを単一実行文脈で接続する。受信バッファを借用しない。
template<std::size_t Capacity=1514> class ManagerNcmFrame {
	static_assert(Capacity>=14 && Capacity<=UINT16_MAX,"invalid Ethernet frame capacity");
	std::uint8_t bytes_[Capacity]{};
	std::size_t size_=0;
	std::uint32_t generation_=0;
	bool online_=false;
	void clear(){ volatile std::uint8_t* p=bytes_; for(std::size_t i=0;i<size_;++i){ p[i]=0; } size_=0; }
public:
	ManagerNcmFrame()=default;
	ManagerNcmFrame(const ManagerNcmFrame&)=delete;
	ManagerNcmFrame& operator=(const ManagerNcmFrame&)=delete;
	~ManagerNcmFrame(){ clear(); }
	// 世代・データインターフェースの状態変化で受信済みフレームを破棄する。
	bool sync(std::uint32_t generation,bool ready){
		const bool online=generation && ready;
		const bool changed=generation!=generation_ || online!=online_;
		if(changed){ clear(); generation_=generation; online_=online; }
		return changed;
	}
	bool online(std::uint32_t generation) const{ return online_ && generation && generation==generation_; }
	// trueは消費または破棄、falseはTinyUSBによる再配送要求。異常入力は再試行しない。
	bool receive(std::uint32_t generation,bool ready,const std::uint8_t* src,std::size_t size){
		if(!ready || !online(generation) || !src || size<14 || size>Capacity){ return true; }
		if(size_){ return false; }
		std::memcpy(bytes_,src,size); size_=size; return true;
	}
	// sinkは即時コピー/処理だけを行い、ポインタを保持しない。失敗時も同じフレームは再配送しない。
	template<class Sink> bool drain(std::uint32_t generation,bool ready,Sink sink){
		if(!ready || !online(generation)){ clear(); return false; }
		if(!size_){ return false; }
		sink(bytes_,size_); clear(); return true;
	}
};
}
