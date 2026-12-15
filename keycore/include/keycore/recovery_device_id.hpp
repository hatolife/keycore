#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
namespace keycore {
// 台帳公開用の個体ID。証明書指紋、Board ID、内部照合タグ、認証資格情報とは別に生成する。
struct RecoveryDeviceId {
	std::array<std::uint8_t,16> bytes{};
	bool valid() const{ for(auto b:bytes){ if(b){ return true; } } return false; }
	bool operator==(const RecoveryDeviceId& other) const{ return bytes==other.bytes; }
	bool operator!=(const RecoveryDeviceId& other) const{ return !(*this==other); }
};
using RecoveryDeviceIdText=std::array<char,37>;
// kc1-に続く32桁の小文字16進表現だけを受理する。全ゼロは不明IDとして拒否する。
inline bool decodeRecoveryDeviceId(RecoveryDeviceId& out,const char* text,std::size_t size){
	out={};
	if(!text || size!=36 || text[0]!='k' || text[1]!='c' || text[2]!='1' || text[3]!='-'){ return false; }
	RecoveryDeviceId candidate;
	auto nibble=[](char c)->int{ if(c>='0' && c<='9'){ return c-'0'; } if(c>='a' && c<='f'){ return c-'a'+10; } return -1; };
	for(std::size_t i=0;i<candidate.bytes.size();++i){ const auto hi=nibble(text[4+2*i]),lo=nibble(text[5+2*i]); if(hi<0 || lo<0){ return false; } candidate.bytes[i]=static_cast<std::uint8_t>((hi<<4)|lo); }
	if(!candidate.valid()){ return false; }
	out=candidate; return true;
}
inline bool encodeRecoveryDeviceId(RecoveryDeviceIdText& out,const RecoveryDeviceId& id){
	out.fill(0);
	if(!id.valid()){ return false; }
	const char digits[]="0123456789abcdef";
	out[0]='k'; out[1]='c'; out[2]='1'; out[3]='-';
	for(std::size_t i=0;i<id.bytes.size();++i){ out[4+2*i]=digits[id.bytes[i]>>4]; out[5+2*i]=digits[id.bytes[i]&15]; }
	return true;
}
// RNGは信頼済みCSPRNGを接続する。乱数取得失敗や全ゼロ時に代替IDを生成しない。
template<class Rng> bool generateRecoveryDeviceId(RecoveryDeviceId& out,Rng rng){
	out={}; RecoveryDeviceId candidate;
	if(!rng(candidate.bytes.data(),candidate.bytes.size()) || !candidate.valid()){ return false; }
	out=candidate; return true;
}
// Virginは保護された初期化状態からのみ返す。欠損・破損・読取り失敗はInvalidとする。
enum class RecoveryDeviceIdState { Virgin, Ready, Invalid };
// Storeは個体固有の保護保存を担当する。guardは信頼済み内部の同一セッション・排他条件とする。
template<class Store,class Guard> bool loadRecoveryDeviceId(RecoveryDeviceId& out,Store& store,Guard guard){
	out={}; RecoveryDeviceId candidate;
	if(!guard() || store.read(candidate)!=RecoveryDeviceIdState::Ready || !candidate.valid() || !guard()){ return false; }
	out=candidate; return true;
}
// 明示初期化時だけ生成する。writeInitialはVirginの再確認と原子的な確定を担当し、既存IDを上書きしない。
// 永続確定後の再読込みと権限の再確認までIDを返さない。確定が不明なら再初期化せず読取りで確認する。
template<class Store,class Rng,class Guard> bool initializeRecoveryDeviceId(RecoveryDeviceId& out,Store& store,Rng rng,Guard guard){
	out={}; RecoveryDeviceId previous,candidate,stored;
	if(!guard() || store.read(previous)!=RecoveryDeviceIdState::Virgin || previous.valid() || !guard() || !generateRecoveryDeviceId(candidate,rng) || !guard()){ return false; }
	if(!store.writeInitial(candidate,guard) || !loadRecoveryDeviceId(stored,store,guard) || stored!=candidate){ return false; }
	out=stored; return true;
}
}
