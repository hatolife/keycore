#pragma once
#include <array>
#include <cstddef>
#include <cstdint>

namespace keycore { namespace rp2350 {
// 0093。A4でコア0だけを使い、Non-secure側にUSBだけを渡す試験方針。
// 読戻し値を検査する。OTP、アクセス権、ロックを設定する機能は持たない。
struct Isolation {
	using Word=std::uint32_t;
	struct Region { Word base,limit; };
	struct Map {
		Word type,control;
		std::array<Word,2> attributes;
		std::array<Region,8> regions;
	};
	struct Snapshot {
		Word chip,rom,critical,debug,debugLock,arch,archStatus;
		Word core,handler,secureControl,masked,core1Off,core1On,core1Done,dmaReset,dmaReady;
		Word lock,forceNs;
		std::array<Word,2> gpio,itns,enabled,pending,active;
		std::array<Word,54> permissions;
		Word aircr,nsacr,secureVectors,nsVectors,nsControl,nsStack,nsLimit;
		Word secureStack,secureLimit,secureInitial,nsInitial;
		Map sau,secure,nonsecure;
	};
	enum class Result { Match, Silicon, Boot, Processor, Access, Interrupt, Attribution, Memory, Entry };
	static constexpr Word Flash=0x10000000, Gate=0x100fffe0, Code=0x20040000, Mailbox=0x20060000, Top=0x20080000;
	static constexpr Word SecureLimit=Code-16384, NsLimit=Top-8192, HandoffReserve=14336;
	static constexpr Word Protected=0x18,Shared=0x1a;
	static constexpr std::size_t Sram4=6,Sram7=9,Usb=13;

	// Armv8-M。属性0は非キャッシュNormal、属性1はDevice-nGnRnE。
	// AP=10は特権読取りのみ、AP=00は特権読書きのみ。データはすべてXN。
	static constexpr Region execute(Word first,Word end){ return {first|4u,(end-32u)|1u}; }
	static constexpr Region data(Word first,Word end){ return {first|1u,(end-32u)|1u}; }
	static constexpr Region device(Word first,Word end){ return {first|0x11u,(end-32u)|3u}; }
	static Map attribution(){
		Map m{};
		m.type=8; m.control=1;
		m.regions[0]={Code,(Top-32u)|1u};
		m.regions[1]={Gate,Gate|3u};
		return m;
	}
	static Map memory(bool secure){
		Map m{};
		m.type=0x800; m.control=3; m.attributes[0]=0x44;
		if(secure){
			m.regions[0]=execute(0,0x8000);
			m.regions[1]=execute(Flash,Gate+32);
			m.regions[2]=data(0x20000000,Code);
			m.regions[3]=data(Code,Top);
			m.regions[4]=data(Top,0x20082000);
			m.regions[5]=device(0x40000000,0x60000000);
			m.regions[6]=device(0xd0000000,0xe0000000);
		}else{
			m.regions[0]=execute(Code,Mailbox);
			m.regions[1]=data(Mailbox,Top);
			m.regions[2]=device(0x50100000,0x50101000);
			m.regions[3]=device(0x50110000,0x50114000);
		}
		return m;
	}
	static bool same(const Map& actual,const Map& expected){
		if(actual.type!=expected.type || actual.control!=expected.control || actual.attributes!=expected.attributes){ return false; }
		for(std::size_t i=0;i<actual.regions.size();++i){
			if(actual.regions[i].base!=expected.regions[i].base || actual.regions[i].limit!=expected.regions[i].limit){ return false; }
		}
		return true;
	}
	template<class Vector> static Result checkWithVectors(const Snapshot& s,Vector read){
		// A3とA4のCHIP_IDのREVISIONは同じ3。ROMの版を別に検査する。
		if((s.chip&0xfffffffeu)!=0x30004926u || s.rom!=4){ return Result::Silicon; }
		// Secure Boot、二つのデバッグ禁止、RISC-V禁止。グリッチ検出器の設定は別に検証する。
		if((s.critical&~0x70u)!=0x20007u || s.debug || s.debugLock!=0x10fu || s.arch || s.archStatus){ return Result::Boot; }
		if(s.core || s.handler || s.secureControl || s.masked!=1 || s.core1Off!=1 || s.core1On || s.core1Done ||
			s.dmaReset!=1 || s.dmaReady){ return Result::Processor; }
		if(s.lock!=15 || s.forceNs!=2 || s.gpio[0] || s.gpio[1]){ return Result::Access; }
		for(std::size_t i=0;i<s.permissions.size();++i){
			const bool shared=(i>=Sram4 && i<=Sram7) || i==Usb;
			if(s.permissions[i]!=(shared?Shared:Protected)){ return Result::Access; }
		}
		// 初回の引渡し前。USB以外の割込みはSecure。割込みはまだ有効にしない。
		if((s.aircr&0xffffu)!=0x4008 || s.nsacr || s.itns[0]!=(1u<<14) || s.itns[1]){ return Result::Interrupt; }
		for(unsigned i=0;i<2;++i){ if(s.enabled[i] || s.pending[i] || s.active[i]){ return Result::Interrupt; } }
		if(!same(s.sau,attribution())){ return Result::Attribution; }
		if(!same(s.secure,memory(true)) || !same(s.nonsecure,memory(false))){ return Result::Memory; }
		// 起動中の保護側はすでにMSPを消費している。初回の引渡しに残す量を検査する。
		if(s.secureVectors!=Flash || s.nsVectors!=Code || s.nsControl || s.nsStack!=Top || s.nsLimit!=NsLimit ||
			s.secureLimit!=SecureLimit || s.secureStack>Code || s.secureStack<SecureLimit+HandoffReserve ||
			(s.secureStack&7u)){ return Result::Entry; }
		// 両方のマップとVTORを検査してから、固定先頭アドレスの初期MSPだけを読む。
		return read(Flash)==Code && read(Code)==Top?Result::Match:Result::Entry;
	}
	static Result check(const Snapshot& s){
		return checkWithVectors(s,[&s](Word address){ return address==Flash?s.secureInitial:s.nsInitial; });
	}
};

namespace isolation_detail {
// RNRは表示対象だけを切り替える。割込みをマスクした起動中に使い、選択番号を戻す。
template<class Registers> bool readMap(Registers* regs,Isolation::Map& map,std::uint32_t type){
	map.type=regs->type; map.control=regs->ctrl;
	const std::uint32_t saved=regs->rnr;
	if(map.type!=type || saved>=map.regions.size()){ return false; }
	bool ok=true;
	for(unsigned i=0;i<map.regions.size();++i){
		regs->rnr=i;
		if(regs->rnr!=i){ ok=false; break; }
		map.regions[i]={regs->rbar,regs->rlar};
	}
	regs->rnr=saved;
	return regs->rnr==saved && ok && regs->ctrl==map.control;
}
}
}}
