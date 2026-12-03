#pragma once
#include <mbedtls/platform_util.h>
#include <cstddef>
#include <cstdint>
namespace keycore {
// 固定長の一時秘密を所有し、解放前にMbed TLSの消去処理を実行する。
template<std::size_t N> class SecretBuffer {
	static_assert(N>0,"empty secret buffer");
	std::uint8_t bytes_[N]{};
public:
	SecretBuffer()=default;
	SecretBuffer(const SecretBuffer&)=delete;
	SecretBuffer& operator=(const SecretBuffer&)=delete;
	SecretBuffer(SecretBuffer&&)=delete;
	SecretBuffer& operator=(SecretBuffer&&)=delete;
	~SecretBuffer(){ clear(); }
	std::uint8_t* data(){ return bytes_; }
	const std::uint8_t* data() const{ return bytes_; }
	static constexpr std::size_t size(){ return N; }
	void clear(){ mbedtls_platform_zeroize(bytes_,N); }
};
}
