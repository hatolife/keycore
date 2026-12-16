#pragma once
#include "selection.hpp"
#include "access.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
namespace keycore {
// KCOA v1/v2の固定長平文は登録候補または認証済み保存庫の内部だけで扱う。固定ID・世代・暗号化は外側の保存庫が担当する。
struct OathRecordView {
	OathKind kind=OathKind::Totp;
	std::uint8_t hash=0,digits=0;
	std::uint16_t period=0,seedSize=0,issuerSize=0,accountSize=0;
	std::uint64_t counter=0;
	const std::uint8_t* seed=nullptr;
	const std::uint8_t* issuer=nullptr;
	const std::uint8_t* account=nullptr;
	OathRecordPolicy policy{};
};
constexpr std::size_t OathRecordBytes=672;
namespace oath_record_detail {
inline std::uint16_t read16(const std::uint8_t* p){ return std::uint16_t(p[0])|(std::uint16_t(p[1])<<8); }
inline bool zero(const std::uint8_t* p,std::size_t size){ for(std::size_t i=0;i<size;++i){ if(p[i]){ return false; } } return true; }
// 非正規UTF-8・制御文字・未使用領域を検査する。表示時は文字列として扱う。
inline bool text(const std::uint8_t* p,std::size_t size){
	if(size>256 || !zero(p+size,256-size)){ return false; }
	for(std::size_t i=0;i<size;){
		std::uint32_t c=p[i++],min=0; unsigned rest=0;
		if(c>=0xc2 && c<=0xdf){ c&=31; min=0x80; rest=1; }
		else if(c>=0xe0 && c<=0xef){ c&=15; min=0x800; rest=2; }
		else if(c>=0xf0 && c<=0xf4){ c&=7; min=0x10000; rest=3; }
		else if(c>=0x80){ return false; }
		if(rest>size-i){ return false; }
		while(rest--){ const auto b=p[i++]; if((b&0xc0)!=0x80){ return false; } c=(c<<6)|(b&63); }
		if(c<min || c>0x10ffff || (c>=0xd800 && c<=0xdfff) || c<32 || (c>=0x7f && c<=0x9f)){ return false; }
	}
	return true;
}
}
// 構造検証のみ行う。借用ビューは元の秘密バッファの寿命内で使用し、登録・計算権限の代用にしない。
inline bool viewOathRecord(const std::uint8_t* p,std::size_t size,OathRecordView& out,bool stored=false){
	using namespace oath_record_detail;
	using oath_record_detail::read16; // configuration.hppのkeycore::read16と区別する。
	out={};
	if(!p || size!=OathRecordBytes || p[0]!='K' || p[1]!='C' || p[2]!='O' || p[3]!='A' || (p[4]!=1 && p[4]!=2) || p[5]>1 || p[6]>2 || (p[7]!=6 && p[7]!=8)){ return false; }
	OathRecordView v; v.kind=static_cast<OathKind>(p[5]); v.hash=p[6]; v.digits=p[7]; v.period=read16(p+8); v.seedSize=read16(p+10); v.issuerSize=read16(p+12); v.accountSize=read16(p+14);
	// v1は従来どおり、v2は追加認可制限を明示する。未知の予約領域は拒否する。
	if(p[4]==1){ if(!zero(p+24,8)){ return false; } }
	else{ v.policy={p[24],p[25],p[26]}; if(!v.policy.valid() || !zero(p+27,5)){ return false; } }
	for(unsigned i=0;i<8;++i){ v.counter|=std::uint64_t(p[16+i])<<(8*i); }
	if(v.kind==OathKind::Totp){ if(v.period<15 || v.period>120 || v.counter){ return false; } }
	else if(v.period || (!stored && v.counter==UINT64_MAX)){ return false; }
	if(v.seedSize<16 || v.seedSize>128 || !v.accountSize || !text(p+32,v.issuerSize) || !text(p+288,v.accountSize) || !zero(p+544+v.seedSize,128-v.seedSize)){ return false; }
	v.issuer=p+32; v.account=p+288; v.seed=p+544; out=v; return true;
}
// 認証済み保存庫から取り出したレコードを一覧用に投影する。シードと内部カウンターは含めない。
struct OathMetadata {
	OathKind kind=OathKind::Totp;
	std::uint8_t hash=0,digits=0;
	std::uint16_t period=0,issuerSize=0,accountSize=0;
	bool exhausted=false;
	OathRecordPolicy policy{};
	std::array<std::uint8_t,256> issuer{},account{};
};
inline bool readOathMetadata(const std::uint8_t* p,std::size_t size,OathMetadata& out){
	out={}; OathRecordView v;
	if(!viewOathRecord(p,size,v,true)){ return false; }
	out.kind=v.kind; out.policy=v.policy; out.hash=v.hash; out.digits=v.digits; out.period=v.period; out.issuerSize=v.issuerSize; out.accountSize=v.accountSize; out.exhausted=v.kind==OathKind::Hotp && v.counter==UINT64_MAX;
	for(std::size_t i=0;i<v.issuerSize;++i){ out.issuer[i]=v.issuer[i]; }
	for(std::size_t i=0;i<v.accountSize;++i){ out.account[i]=v.account[i]; }
	return true;
}
// 認証済みレコードの一時バッファ内の認可マスクだけを変更する。
inline bool changeOathRecordPolicy(std::uint8_t* p,std::size_t size,const OathRecordPolicy& policy){
	OathRecordView v;
	if(!policy.valid() || !viewOathRecord(p,size,v,true)){ return false; }
	p[4]=2; p[24]=policy.enabled; p[25]=policy.fresh; p[26]=policy.physical; return true;
}
// 認証済みレコードの一時バッファだけを更新する。原子的な暗号化保存と結果の確定は呼出し側の責務とする。
inline bool advanceOathRecordCounter(std::uint8_t* p,std::size_t size,std::uint64_t expected){
	OathRecordView v;
	if(!viewOathRecord(p,size,v,true) || v.kind!=OathKind::Hotp || v.counter!=expected || expected==UINT64_MAX){ return false; }
	const auto next=expected+1;
	for(unsigned i=0;i<8;++i){ p[16+i]=static_cast<std::uint8_t>(next>>(8*i)); }
	return true;
}
}
