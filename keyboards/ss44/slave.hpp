#pragma once
#include "board.hpp"
#include "scan_quiet.hpp"
#include <matrix.hpp>
#include <protocol.hpp>
namespace ss44 {
using Frame=keycore::SplitFrame<KeysPerSide>;
class Slave {
	std::array<keycore::Debounce,KeysPerSide> debounce_{},physicalDebounce_{};
	keycore::Matrix matrix_{MatrixMap.data(),debounce_.data(),Rows,Cols,KeysPerSide};
	Frame::Keys keys_{};
	ScanQuiet quiet_;
public:
	Slave()=default;
	Slave(const Slave&)=delete;
	Slave& operator=(const Slave&)=delete;
	// 通常入力の状態を物理解放の証拠として使わない。
	template<class Select,class Read,class End> void scan(std::uint32_t now,std::uint32_t delay,std::uint32_t physicalDelay,Select select,Read read,End end){
		matrix_.scanObserved(now,delay,select,read,end,[&](std::size_t key,bool raw,std::uint32_t t){ physicalDebounce_[key].update(raw,t,physicalDelay); },[&](keycore::Event e){ keys_[e.key]=e.down; });
		quiet_.sample(now,physicalDelay,physicalDebounce_);
	}
	template<class Select,class Read,class End> void scan(std::uint32_t now,std::uint32_t delay,Select select,Read read,End end){ scan(now,delay,delay,select,read,end); }
	bool rawReleased(std::uint32_t now) const{
		if(!quiet_.released(now)){ return false; }
		for(bool down:keys_){ if(down){ return false; } }
		return true;
	}
	const Frame::Keys& keys() const{ return keys_; }
	bool respond(const Frame& request,Frame& reply) const{
		if(request.kind!=keycore::SplitKind::Poll){ return false; }
		reply=Frame{}; reply.kind=keycore::SplitKind::State; reply.sequence=request.sequence; reply.version=request.version; reply.keys=keys_; return true;
	}
	bool respond(const Frame& request,Frame& reply,std::uint32_t now) const{
		if(!respond(request,reply)){ return false; }
		reply.rawReleased=reply.version==2 && rawReleased(now); return true;
	}
};
}
