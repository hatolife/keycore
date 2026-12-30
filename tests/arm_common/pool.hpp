#pragma once
#include <algorithm>
#include <cstdint>
#include <mbedtls/platform_util.h>

namespace {
using Word=std::uint32_t;
using Byte=std::uint8_t;
// 32 B単位で確保し、解放時に割当範囲を消去する。呼出し側で試験対象別に分ける。
template<Word Count> struct FixedPool {
	static_assert(Count && Count<=65535,"length metadata");
	static constexpr Word Unit=32,Units=Count;
	alignas(8) Byte heap[Units*Unit];
	std::uint16_t taken[Units];
	Word live,peak,allocations,extent;
	void* alloc(std::size_t count,std::size_t n){
		if(!count || !n || n>sizeof(heap)/count){ return nullptr; }
		const Word units=(n*count+Unit-1)/Unit;
		for(Word i=0;i+units<=Units;){
			if(taken[i]){ i+=taken[i]; continue; }
			Word end=i;
			while(end<i+units && !taken[end]){ ++end; }
			if(end!=i+units){ i=end; continue; }
			taken[i]=units;
			++allocations;
			live+=units;
			peak=std::max(peak,live);
			extent=std::max(extent,end);
			auto* bytes=heap+i*Unit;
			std::fill_n(bytes,units*Unit,0);
			return bytes;
		}
		return nullptr;
	}
	void release(void* p){
		const auto offset=reinterpret_cast<std::uintptr_t>(p)-reinterpret_cast<std::uintptr_t>(heap);
		REQUIRE(offset<sizeof(heap) && offset%Unit==0);
		const Word slot=offset/Unit;
		REQUIRE(taken[slot] && live>=taken[slot]);
		mbedtls_platform_zeroize(p,taken[slot]*Unit);
		live-=taken[slot];
		taken[slot]=0;
	}
};
using Pool=FixedPool<640>;
}
