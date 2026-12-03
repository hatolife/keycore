#pragma once
#include <dynamic_keymap.hpp>
#include <array>
namespace keycore {
// ワイヤー形式は固定長で、構造体のパディングやCPUのエンディアンに依存しない。
using ConfigPacket=std::array<std::uint8_t,16>;
enum class ConfigOp:std::uint8_t { Info=1, Get=2, Set=3, BoardId=4 };
enum class ConfigStatus:std::uint8_t { Ok=0, Version=1, Invalid=2, Unsupported=3, Denied=4, Busy=5 };
inline std::uint16_t read16(const std::uint8_t* p){ return static_cast<std::uint16_t>(p[0] | (static_cast<unsigned>(p[1])<<8)); }
inline void write16(std::uint8_t* p,std::uint16_t value){ p[0]=static_cast<std::uint8_t>(value); p[1]=static_cast<std::uint8_t>(value>>8); }
inline void encodeAction(std::uint8_t* p,Action a){
	p[0]=a.usage; p[1]=a.mods; p[2]=a.layer; p[3]=(a.dual?1u:0u)|(a.transparent?2u:0u);
}
inline bool decodeAction(const std::uint8_t* p,Action& a){
	if(p[3]&0xfcu){ return false; }
	a=Action{p[0],p[1],p[2],(p[3]&1u)!=0,(p[3]&2u)!=0};
	return true;
}
class Configuration {
	DynamicKeymap& map_;
	const std::uint32_t board_;
public:
	explicit Configuration(DynamicKeymap& map,std::uint32_t board=0):map_(map),board_(board){}
	// 単回承認用に候補の全項目を検証し、現行Actionを固定する。RAM変更は行わない。
	bool prepareSet(const ConfigPacket& req,std::array<std::uint8_t,4>& baseline) const{
		if(req[0]!=1 || req[1]!=3 || req[3] || req[7]){ return false; }
		for(std::size_t i=12;i<req.size();++i){ if(req[i]){ return false; } }
		Action current{},candidate{};
		if(!map_.get(req[6],read16(req.data()+4),current) || !decodeAction(req.data()+8,candidate) || !map_.validAction(candidate)){ return false; }
		encodeAction(baseline.data(),current); return true;
	}
	// 書き込み許可と入力停止状態は信頼できるボード側から渡す。USBの値は使わない。
	ConfigPacket process(const ConfigPacket& req,bool writeAllowed=false,bool idle=false){
		ConfigPacket res{};
		res[0]=1; res[1]=req[1]; res[2]=req[2];
		auto fail=[&](ConfigStatus s){ res[3]=static_cast<std::uint8_t>(s); return res; };
		if(req[0]!=1){ return fail(ConfigStatus::Version); }
		if(req[3] || req[7]){ return fail(ConfigStatus::Invalid); }
		for(std::size_t i=12;i<req.size();++i){ if(req[i]){ return fail(ConfigStatus::Invalid); } }
		const auto op=static_cast<ConfigOp>(req[1]);
		if(op==ConfigOp::BoardId){
			for(std::size_t i=4;i<12;++i){ if(req[i]){ return fail(ConfigStatus::Invalid); } }
			if(!board_){ return fail(ConfigStatus::Unsupported); }
			if(!map_.valid()){ return fail(ConfigStatus::Invalid); }
			for(unsigned i=0;i<4;++i){ res[8+i]=static_cast<std::uint8_t>(board_>>(8*i)); }
			return res;
		}
		if(op==ConfigOp::Info){
			for(std::size_t i=4;i<12;++i){ if(req[i]){ return fail(ConfigStatus::Invalid); } }
			if(!map_.valid()){ return fail(ConfigStatus::Invalid); }
			write16(&res[4],static_cast<std::uint16_t>(map_.keys())); res[6]=static_cast<std::uint8_t>(map_.layers()); res[8]=writeAllowed?1:0; res[9]=idle?1:0;
			return res;
		}
		if(op!=ConfigOp::Get && op!=ConfigOp::Set){ return fail(ConfigStatus::Unsupported); }
		const auto key=read16(&req[4]); const auto layer=req[6];
		Action a{};
		if(op==ConfigOp::Get){
			for(std::size_t i=8;i<12;++i){ if(req[i]){ return fail(ConfigStatus::Invalid); } }
			if(!map_.get(layer,key,a)){ return fail(ConfigStatus::Invalid); }
		}else{
			if(!writeAllowed){ return fail(ConfigStatus::Denied); }
			if(!idle){ return fail(ConfigStatus::Busy); }
			if(!decodeAction(&req[8],a) || !map_.set(layer,key,a)){ return fail(ConfigStatus::Invalid); }
		}
		write16(&res[4],key); res[6]=layer; encodeAction(&res[8],a);
		return res;
	}
};
}
