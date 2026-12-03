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
	template<class Select,class Read,class End,class Emit> void scan(std::uint32_t now,std::uint32_t delay,Select select,Read read,End end,Emit emit){
		for(std::size_t r=0;r<rows_;++r){
			select(r);
			for(std::size_t c=0;c<cols_;++c){ auto k=map_[r*cols_+c]; if(k<keys_ && states_[k].update(read(c),now,delay)){ emit(Event{k,states_[k].stable,now}); } }
			end(r);
		}
	}
};
}
