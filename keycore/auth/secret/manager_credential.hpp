#pragma once
#include "secret_buffer.hpp"
#include <keycore/manager_attempt_budget.hpp>
#include <mbedtls/pkcs5.h>
#include <mbedtls/hkdf.h>
extern "C" {
#include <mbedtls/constant_time.h>
}
#include <array>
namespace keycore {
// 試作用の論理レコード。永続化時は構造体の生バイトを使用せず、版付き形式で検証する。
struct ManagerCredential {
	std::uint32_t generation=0, iterations=0;
	std::uint8_t version=0;
	std::array<std::uint8_t,16> salt{};
	std::array<std::uint8_t,32> verifier{};
};
// RP2040での処理時間・容量評価前の候補値。弱い設定への自動降格は行わない。
constexpr std::uint32_t ManagerKdfMin=600000, ManagerKdfMax=2000000;
constexpr std::size_t ManagerPasswordMin=8, ManagerPasswordMax=128;
namespace manager_credential_detail {
inline bool validPassword(const std::uint8_t* password,std::size_t size){ return password && size>=ManagerPasswordMin && size<=ManagerPasswordMax; }
inline bool nonzero(const std::array<std::uint8_t,16>& salt){ for(const auto b:salt){ if(b){ return true; } } return false; }
inline bool valid(const ManagerCredential& record){ return record.version==1 && record.generation && record.iterations>=ManagerKdfMin && record.iterations<=ManagerKdfMax && nonzero(record.salt); }
inline bool root(const ManagerCredential& record,const std::uint8_t* password,std::size_t size,SecretBuffer<32>& out){
	return mbedtls_pkcs5_pbkdf2_hmac_ext(MBEDTLS_MD_SHA256,password,size,record.salt.data(),record.salt.size(),record.iterations,out.size(),out.data())==0;
}
template<std::size_t N> bool expand(const SecretBuffer<32>& root,const char (&label)[N],std::uint8_t* out){
	const auto* md=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
	return md && mbedtls_hkdf_expand(md,root.data(),root.size(),reinterpret_cast<const unsigned char*>(label),N-1,out,32)==0;
}
}
// 登録用の候補レコードだけを生成する。rngは信頼できる暗号乱数源とし、永続化・登録許可は上位処理が担う。
template<class Rng> bool createManagerCredential(ManagerCredential& out,std::uint32_t generation,std::uint32_t iterations,const std::uint8_t* password,std::size_t size,Rng rng,SecretBuffer<32>* wrapping=nullptr){
	using namespace manager_credential_detail;
	if(wrapping){ wrapping->clear(); }
	if(!validPassword(password,size) || !generation || iterations<ManagerKdfMin || iterations>ManagerKdfMax){ return false; }
	// 登録候補の照合値は検証済みの出力にだけ残す。KDFの途中失敗でも作業用コピーを消去する。
	struct Draft {
		ManagerCredential value{};
		~Draft(){ mbedtls_platform_zeroize(&value,sizeof value); }
	} scratch;
	auto& candidate=scratch.value;
	candidate.version=1; candidate.generation=generation; candidate.iterations=iterations;
	if(!rng(candidate.salt.data(),candidate.salt.size()) || !valid(candidate)){ return false; }
	SecretBuffer<32> material;
	if(!root(candidate,password,size,material) || !expand(material,"KeyCore/Manager/v1/verify",candidate.verifier.data())){ return false; }
	if(wrapping && !expand(material,"KeyCore/Manager/v1/wrap",wrapping->data())){ wrapping->clear(); return false; }
	out=candidate; return true;
}
// 必ず試行制限の照合コールバック内から呼ぶ。保存庫保護鍵は結果Acceptedと最終許可が成立するまで公開しない。
inline ManagerVerifyResult verifyManagerCredential(const ManagerCredential& record,std::uint32_t generation,const std::uint8_t* password,std::size_t size,SecretBuffer<32>* wrapping=nullptr){
	using namespace manager_credential_detail;
	if(wrapping){ wrapping->clear(); }
	if(!valid(record) || record.generation!=generation){ return ManagerVerifyResult::Error; }
	if(!validPassword(password,size)){ return ManagerVerifyResult::Mismatch; }
	SecretBuffer<32> material,verifier;
	if(!root(record,password,size,material) || !expand(material,"KeyCore/Manager/v1/verify",verifier.data())){ return ManagerVerifyResult::Error; }
	if(mbedtls_ct_memcmp(verifier.data(),record.verifier.data(),verifier.size())!=0){ return ManagerVerifyResult::Mismatch; }
	if(wrapping && !expand(material,"KeyCore/Manager/v1/wrap",wrapping->data())){ wrapping->clear(); return ManagerVerifyResult::Error; }
	return ManagerVerifyResult::Match;
}
}
