#pragma once
#include "local_physical.hpp"
namespace ss44 {
// 承認待ち中だけ対象キーの新規押下を捕捉し、押下から解放までの出力先を固定する。
template<std::size_t N> class LocalCapture {
	static_assert(N>0 && N<=32,"local capture key count");
	static constexpr std::uint32_t Allowed=0xffffffffu>>(32-N);
	std::uint32_t requested_=0,suppressed_=0,last_=0;
	bool ready_=false,scanned_=false;
public:
	bool requested() const{ return requested_!=0; }
	void request(std::uint32_t mask){
		if(mask&~Allowed){ mask=0; }
		if(mask!=requested_){ requested_=mask; ready_=false; }
	}
	void begin(std::uint32_t now){
		if(!scanned_ || now-last_>5u){ ready_=false; }
		scanned_=true; last_=now;
	}
	// 左側のデバウンス済みイベント専用。通常出力済みの押下に対応する解放は奪わない。
	bool forward(keycore::Event event){
		if(event.key>=N){ return true; }
		const auto bit=std::uint32_t{1}<<event.key;
		if(!event.down){ if(suppressed_&bit){ suppressed_&=~bit; return false; } return true; }
		if(suppressed_&bit){ return false; }
		if(ready_ && (requested_&bit)){ suppressed_|=bit; return false; }
		return true;
	}
	// 捕捉を開始するには新しい走査で全ローカルキーの解放を確認する。
	bool finish(const LocalPhysicalSample& sample){
		if(!requested_){ return false; }
		if((sample.stable&requested_&~suppressed_) || (suppressed_&~requested_)){ ready_=false; }
		if(!ready_ && !(sample.raw|sample.stable|suppressed_)){ ready_=true; }
		return ready_;
	}
};
}
