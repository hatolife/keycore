#pragma once
#include "manager_recovery.hpp"
namespace keycore {
// 版付き固定長形式。改変検出と最新世代の検証は信頼済み永続化層の責務とする。
using ManagerOwnerImage=std::array<std::uint8_t,252>;
namespace manager_owner_format_detail {
inline void put32(std::uint8_t* out,std::uint32_t v){ for(unsigned i=0;i<4;++i){ out[i]=static_cast<std::uint8_t>(v>>(8*i)); } }
inline std::uint32_t get32(const std::uint8_t* in){ std::uint32_t v=0; for(unsigned i=0;i<4;++i){ v|=std::uint32_t(in[i])<<(8*i); } return v; }
inline void putAttempt(std::uint8_t* out,const ManagerAttemptRecord& a){ put32(out,a.credentialGeneration); put32(out+4,a.revision); out[8]=a.remaining; }
inline ManagerAttemptRecord getAttempt(const std::uint8_t* in){ return {get32(in),get32(in+4),in[8]}; }
}
inline bool encodeManagerOwner(ManagerOwnerImage& out,const RecoverySnapshot& record,std::uint8_t limit){
	using namespace manager_owner_format_detail;
	if(!validRecoverySnapshot(record,limit)){ return false; }
	ManagerOwnerImage candidate{{'K','C','M','O',1}};
	const auto& c=record.owner.credential;
	candidate[5]=c.version; put32(candidate.data()+6,c.generation); put32(candidate.data()+10,c.iterations);
	std::copy(c.salt.begin(),c.salt.end(),candidate.begin()+14); std::copy(c.verifier.begin(),c.verifier.end(),candidate.begin()+30);
	putAttempt(candidate.data()+62,record.owner.attempts); putAttempt(candidate.data()+71,record.owner.recoveryAttempts);
	std::copy(record.owner.keys.begin(),record.owner.keys.end(),candidate.begin()+80); out=candidate; return true;
}
// expectedは保存画像自身から抽出せず、検証済み永続化層から受け取る。失敗時にoutは変更しない。
inline bool decodeManagerOwner(RecoverySnapshot& out,const VaultBinding& expected,const std::uint8_t* in,std::size_t size,std::uint8_t limit){
	using namespace manager_owner_format_detail;
	if(!in || size!=ManagerOwnerImage{}.size() || in[0]!='K' || in[1]!='C' || in[2]!='M' || in[3]!='O' || in[4]!=1){ return false; }
	RecoverySnapshot candidate; candidate.binding=expected;
	auto& c=candidate.owner.credential;
	c.version=in[5]; c.generation=get32(in+6); c.iterations=get32(in+10);
	std::copy_n(in+14,c.salt.size(),c.salt.begin()); std::copy_n(in+30,c.verifier.size(),c.verifier.begin());
	candidate.owner.attempts=getAttempt(in+62); candidate.owner.recoveryAttempts=getAttempt(in+71);
	std::copy_n(in+80,candidate.owner.keys.size(),candidate.owner.keys.begin());
	if(!validRecoverySnapshot(candidate,limit)){ return false; }
	out=candidate; return true;
}
}
