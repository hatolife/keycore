#pragma once
#include "local_capture.hpp"
namespace ss44 {
// 承認とOTPは同じ捕捉器を共有する。承認の要求が常に優先し、旧捕捉の解放は通常出力へ戻さない。
template<std::size_t N> class OathLocalCapture {
	static_assert(N>0 && N<=32,"local capture key count");
	static constexpr std::uint32_t Allowed=0xffffffffu>>(32-N);
	LocalCapture<N> capture_;
	std::uint32_t approval_=0,otp_=0;
public:
	bool requested() const{ return capture_.requested(); }
	void request(std::uint32_t mask){
		if(mask==approval_ && !mask){ return; }
		if(mask && otp_){ otp_=0; capture_.request(0); }
		approval_=mask; capture_.request(approval_);
	}
	bool requestOath(std::uint32_t mask){
		if(approval_ || (mask&~Allowed)){ mask=0; }
		if(mask!=otp_){ otp_=mask; if(!approval_){ capture_.request(otp_); } }
		return otp_!=0;
	}
	std::uint32_t oathMask() const{ return otp_; }
	void begin(std::uint32_t now){ capture_.begin(now); }
	bool forward(keycore::Event event){ return capture_.forward(event); }
	bool finish(const LocalPhysicalSample& sample){ return capture_.finish(sample); }
};
}
