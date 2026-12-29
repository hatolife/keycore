#pragma once
#include <matrix.hpp>
#include <bus.hpp>

namespace sss44 {
// FG16の切断後もキャリアに残る信号だけを走査に使う。
constexpr unsigned Rows[]={23,22,18,15}, Cols[]={24,4,3,2,29,0};
constexpr unsigned Data=10, Vbus=25, Baud=38400;
constexpr std::size_t Count=22;
constexpr std::uint32_t DebounceMs=5, LinkMs=60;
constexpr std::size_t Physical[]={
	0,1,2,3,4,5,
	6,7,8,9,10,11,
	12,13,14,15,16,17,
	18,19,20,21,Count,Count
};
using Keys=keycore::SplitFrame<Count>::Keys;

// 走査開始直後やバウンス中には生入力の全解放を伝えない。
class Scanner {
	keycore::Debounce states_[Count]{};
	keycore::Matrix matrix_{Physical,states_,4,6,Count};
	Keys keys_{};
	keycore::Debounce released_{};
public:
	Scanner()=default;
	Scanner(const Scanner&)=delete;
	Scanner& operator=(const Scanner&)=delete;
	template<class Pins> void scan(Pins& pins,std::uint32_t now){
		bool clear=true;
		matrix_.scanObserved(now,DebounceMs,
			[&](std::size_t r){ pins.select(Rows[r]); },
			[&](std::size_t c){ return pins.low(Cols[c]); },
			[&](std::size_t r){ pins.release(Rows[r]); },
			[&](std::size_t,bool raw,std::uint32_t){ if(raw){ clear=false; } },
			[&](keycore::Event e){ keys_[e.key]=e.down; });
		for(bool down:keys_){ if(down){ clear=false; } }
		released_.update(clear,now,clear?DebounceMs:0);
	}
	const Keys& keys() const{ return keys_; }
	bool raw(std::size_t i) const{ return i<Count && states_[i].candidate; }
	bool released() const{ return released_.candidate && released_.stable; }
};

template<class Port> class Right {
	keycore::SplitBusSlave<Count,Port> bus_;
public:
	explicit Right(Port& port):bus_(port,2,12){}
	void step(std::uint32_t now,const Scanner& scan){ bus_.step(now,scan.keys(),scan.released()); }
};
}
