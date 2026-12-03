#pragma once
#include <protocol.hpp>
#include <deque>
constexpr int pio1=1;
extern bool remoteRaw;
class PioHalfDuplex {
	using Frame=keycore::SplitFrame<22>;
	Frame::Wire tx_{};
	std::size_t used_=0;
	std::deque<std::uint8_t> rx_;
public:
	enum class ReadResult { Empty, Byte, Fault };
	PioHalfDuplex(int,unsigned,unsigned,unsigned){}
	bool init(unsigned){ return true; }
	bool beginTx(std::size_t n){ used_=0; return n==tx_.size(); }
	bool write(std::uint8_t v){ if(used_==tx_.size()){ return false; } tx_[used_++]=v; return true; }
	bool drained(){
		Frame request; if(used_!=tx_.size() || !Frame::decode(tx_,request)){ return false; }
		Frame response; response.kind=keycore::SplitKind::State; response.sequence=request.sequence; response.version=request.version; response.rawReleased=remoteRaw && request.version==2;
		for(auto v:response.encode()){ rx_.push_back(v); } return true;
	}
	void abort(){ used_=0; rx_.clear(); }
	ReadResult read(std::uint8_t& v){ if(rx_.empty()){ return ReadResult::Empty; } v=rx_.front(); rx_.pop_front(); return ReadResult::Byte; }
};
