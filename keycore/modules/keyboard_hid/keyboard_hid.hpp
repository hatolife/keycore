#pragma once
#include <keycore/event.hpp>
#include <array>
namespace keycore {
struct Report { std::uint8_t mods=0; std::array<std::uint8_t,6> keys{}; };
inline bool operator==(const Report& a,const Report& b){ return a.mods==b.mods && a.keys==b.keys; }
class Hid {
	std::array<unsigned,256> counts_{};
	std::array<unsigned,8> mods_{};
public:
	void apply(Action a,bool down){
		if(a.usage){ auto& n=counts_[a.usage]; if(down){ ++n; }else if(n){ --n; } }
		for(unsigned i=0;i<8;++i){ if(a.mods&(1u<<i)){ auto& n=mods_[i]; if(down){ ++n; }else if(n){ --n; } } }
	}
	// 6KROと追加レポート形式で同じ押下状態を参照する。
	bool pressed(std::uint8_t usage) const{ return counts_[usage]!=0; }
	Report report() const{
		Report r;
		for(unsigned i=0;i<8;++i){ if(mods_[i]){ r.mods|=1u<<i; } }
		std::size_t n=0;
		for(unsigned i=1;i<256;++i){ if(!counts_[i]){ continue; } if(n==r.keys.size()){ r.keys.fill(1); return r; } r.keys[n++]=static_cast<std::uint8_t>(i); }
		return r;
	}
};
class ReportQueue {
	std::array<Report,32> q_{};
	std::size_t head_=0, size_=0;
	Report last_{};
	bool overflow_=false;
public:
	void push(Report r){
		if(r==last_){ return; }
		last_=r;
		if(size_==q_.size()){ head_=size_=0; overflow_=true; }
		q_[(head_+size_)%q_.size()]=r;
		++size_;
	}
	const Report* front() const{ if(!size_){ return nullptr; } return &q_[head_]; }
	void pop(){ if(size_){ head_=(head_+1)%q_.size(); --size_; } }
	void resync(){ head_=0; size_=1; q_[0]=last_; }
	bool overflowed() const{ return overflow_; }
};
}
