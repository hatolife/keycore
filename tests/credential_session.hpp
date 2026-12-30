#pragma once
#include "assertion_session.hpp"
#include "../keycore/platform/rp2350/credential_authority.hpp"

namespace {
// 先頭2 Bは長さ。要求の末尾を0で埋め、RPハッシュと試験用のトークンを続ける。
struct Message {
	static constexpr unsigned Max=1024,Size=2+Max+64;
	const Byte* bytes;
	const Byte* data() const{ return bytes+2; }
	unsigned size() const{ return unsigned(bytes[0])+unsigned(bytes[1])*256; }
	ElementHash digest() const{
		ElementHash hash{};
		CHECK(size() && size()<=Max && !mbedtls_sha256(data(),size(),hash.data(),0));
		return hash;
	}
	template<class Proof> void authorize(Proof& proof,const CtapOperation& op,Byte permission) const{
		proof.operation=op;
		std::copy_n(data()+Max,32,proof.rp.begin());
		std::copy_n(data()+Max+32,32,proof.token.data());
		proof.issued=op.start-10; proof.duration=15000;
		proof.permissions=permission; proof.verified=true;
	}
};
bool empty(const CredentialReply& r){ return !r.size && r.bytes==decltype(r.bytes){}; }
}
