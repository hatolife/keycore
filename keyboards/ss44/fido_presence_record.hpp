#pragma once
#include "fido_presence_policy.hpp"
namespace ss44 {
// ボードが備えるローカル入力源だけを許可する。非準拠の自動承認・BOOTSELへの変更は別構成とする。
struct FidoPresenceConfig {
	keycore::PresencePolicy presence=FidoPolicy;
	FidoInputPolicy input=FidoInput;
	FidoNoticeStyle notice=FidoNotice;
	std::uint32_t mask() const{
		if(presence.mode==keycore::PresenceMode::Any){ return ConfigAllowedKeys; }
		return static_cast<std::uint32_t>(presence.keys);
	}
	// 履歴の予約集合を越える変更には、保存済み画像を含む明示的な移行が必要となる。
	bool withinReservedKeys(std::uint32_t reserved) const{ return !(mask()&~reserved); }
	bool valid(std::uint32_t settingKeys) const{
		using M=keycore::PresenceMode;
		if(!keycore::PhysicalPresence::valid(presence,ConfigAllowedKeys) || static_cast<unsigned>(input)>2 || static_cast<unsigned>(notice)>2){ return false; }
		if(presence.mode!=M::Any && presence.mode!=M::Key && presence.mode!=M::Hold && presence.mode!=M::Chord){ return false; }
		if(presence.mode!=M::Any && (mask()&(ConfigEntryKeys|settingKeys))){ return false; }
		if(input==FidoInputPolicy::SuppressOnSuccess){
			if(presence.mode!=M::Hold && presence.mode!=M::Chord){ return false; }
			const auto rest=mask()&(mask()-1u);
			if(rest && (rest&(rest-1u))){ return false; }
		}
		return true;
	}
};
// KC製品内の保護設定の平文形式。完全性・最新世代・所有者認証は上位層で検証する。
using FidoPresenceRecord=std::array<std::uint8_t,16>;
inline bool encodeFidoPresence(FidoPresenceRecord& out,const FidoPresenceConfig& p,std::uint32_t settingKeys){
	if(!p.valid(settingKeys)){ return false; }
	FidoPresenceRecord next{{'K','C','F','P',1,static_cast<std::uint8_t>(p.presence.mode),static_cast<std::uint8_t>(p.input),static_cast<std::uint8_t>(p.notice)}};
	for(unsigned i=0;i<4;++i){ next[8+i]=static_cast<std::uint8_t>(p.presence.keys>>(8*i)); next[12+i]=static_cast<std::uint8_t>(p.presence.holdMs>>(8*i)); }
	out=next; return true;
}
// 不正形式は既定値への復帰とみなさず、既存設定を変更せず拒否する。
inline bool decodeFidoPresence(FidoPresenceConfig& out,const std::uint8_t* data,std::size_t size,std::uint32_t settingKeys){
	if(!data || size!=FidoPresenceRecord{}.size() || data[0]!='K' || data[1]!='C' || data[2]!='F' || data[3]!='P' || data[4]!=1){ return false; }
	FidoPresenceConfig next{{static_cast<keycore::PresenceMode>(data[5]),0,0},static_cast<FidoInputPolicy>(data[6]),static_cast<FidoNoticeStyle>(data[7])};
	for(unsigned i=0;i<4;++i){ next.presence.keys|=static_cast<std::uint64_t>(data[8+i])<<(8*i); next.presence.holdMs|=static_cast<std::uint32_t>(data[12+i])<<(8*i); }
	if(!next.valid(settingKeys)){ return false; }
	out=next; return true;
}
}
