#pragma once
#include "../secret/secret_buffer.hpp"
#include <mbedtls/hkdf.h>
#include <algorithm>
#include <array>
namespace keycore {
// 所有者保存庫の暗号乱数由来ルート鍵からOATH専用鍵を導出する。保存庫IDと物理レコードIDは信頼済み設定から与える。
// 既存の評価用保存庫は自動変換しない。製品の初回登録・再暗号化・物理解除は同じ導出条件を使用する。
class OathVaultKey {
	const std::array<std::uint8_t,16> vault_;
	const std::uint32_t record_;
public:
	static constexpr bool SupportsFeatureUnlock=true;
	OathVaultKey(const std::array<std::uint8_t,16>& vault,std::uint32_t record):vault_(vault),record_(record){}
	bool derive(SecretBuffer<32>& out,const SecretBuffer<32>& root) const{
		if(&out==&root){ return false; }
		out.clear();
		if(!record_ || std::all_of(vault_.begin(),vault_.end(),[](std::uint8_t b){ return !b; }) || std::all_of(root.data(),root.data()+root.size(),[](std::uint8_t b){ return !b; })){ return false; }
		const char label[]="KeyCore/OATH/v1/vault-key";
		std::array<std::uint8_t,sizeof(label)-1+16+4> info{};
		std::copy_n(label,sizeof(label)-1,info.begin()); std::copy(vault_.begin(),vault_.end(),info.begin()+sizeof(label)-1);
		for(unsigned i=0;i<4;++i){ info[sizeof(label)-1+16+i]=static_cast<std::uint8_t>(record_>>(8*i)); }
		const auto* md=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
		if(!md || mbedtls_hkdf_expand(md,root.data(),root.size(),info.data(),info.size(),out.data(),out.size())!=0 || std::all_of(out.data(),out.data()+out.size(),[](std::uint8_t b){ return !b; }) || std::equal(out.data(),out.data()+out.size(),root.data())){ out.clear(); return false; }
		return true;
	}
};
}
