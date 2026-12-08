#pragma once
#include <keycore/event.hpp>
#include <debounce.hpp>
namespace keycore {
// 無効セルを除外し、ボード固有の走査方法をコールバックに分離する。
class Matrix {
	const std::size_t* map_;
	Debounce* states_;
	std::size_t rows_, cols_, keys_;
public:
	Matrix(const std::size_t* map,Debounce* states,std::size_t rows,std::size_t cols,std::size_t keys):map_(map),states_(states),rows_(rows),cols_(cols),keys_(keys){}
	// 生入力を一度だけ読み、独立した観測器と通常入力処理に同じ値を渡す。
	template<class Select,class Read,class End,class Policy,class Emit> void scanWithPolicy(std::uint32_t now,Select select,Read read,End end,Policy policy,Emit emit){
		for(std::size_t r=0;r<rows_;++r){
			select(r);
			for(std::size_t c=0;c<cols_;++c){ auto k=map_[r*cols_+c]; if(k>=keys_){ continue; } const bool raw=read(c); const auto delay=policy(k,raw,now); if(states_[k].update(raw,now,delay)){ emit(Event{k,states_[k].stable,now}); } }
			end(r);
		}
	}
	template<class Select,class Read,class End,class Observe,class Emit> void scanObserved(std::uint32_t now,std::uint32_t delay,Select select,Read read,End end,Observe observe,Emit emit){ scanWithPolicy(now,select,read,end,[&](std::size_t k,bool raw,std::uint32_t t){ observe(k,raw,t); return delay; },emit); }
	template<class Select,class Read,class End,class Emit> void scan(std::uint32_t now,std::uint32_t delay,Select select,Read read,End end,Emit emit){ scanObserved(now,delay,select,read,end,[](std::size_t,bool,std::uint32_t){},emit); }
};
}
