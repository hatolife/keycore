#pragma once
#include <cstdint>
namespace keycore {
// 暗号ライブラリに依存しないOTP数値専用の消去ガード。所有変数より先に破棄する。
class OathCodeCleanup {
	std::uint32_t& value_;
public:
	explicit OathCodeCleanup(std::uint32_t& value):value_(value){}
	OathCodeCleanup(const OathCodeCleanup&)=delete;
	OathCodeCleanup& operator=(const OathCodeCleanup&)=delete;
	~OathCodeCleanup(){ static_cast<volatile std::uint32_t&>(value_)=0; }
};
}
