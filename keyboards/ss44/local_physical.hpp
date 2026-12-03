#pragma once
#include <debounce.hpp>
#include <array>
namespace ss44 {
struct LocalPhysicalSample { std::uint32_t raw=0,stable=0,now=0; };
// ローカルの実走査だけで更新し、同じサンプルを複数回使用しない。
template<std::size_t N> class LocalPhysicalInput {
	static_assert(N>0 && N<=32,"local physical key count");
	LocalPhysicalSample sample_{};
	bool pending_=false;
public:
	void capture(std::uint32_t now,const std::array<keycore::Debounce,N>& states){
		sample_={0,0,now};
		for(std::size_t i=0;i<N;++i){ const auto bit=std::uint32_t{1}<<i; if(states[i].candidate){ sample_.raw|=bit; } if(states[i].stable){ sample_.stable|=bit; } }
		pending_=true;
	}
	bool take(LocalPhysicalSample& out){ if(!pending_){ return false; } out=sample_; pending_=false; return true; }
	void reset(){ sample_={}; pending_=false; }
};
}
