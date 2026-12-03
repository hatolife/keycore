#pragma once
#include "reserved_port.h"
#include <reserved_flash.hpp>
#include <pico/multicore.h>
namespace keycore {
// 予約版のみリンク可能なCポートをReservedFlashへ接続する。
class Rp2040FlashPort {
public:
	bool onCore0() const{ return get_core_num()==0; }
	FlashEnter enter(){
		switch(keycore_flash_enter()){
		case KC_FLASH_ACQUIRED: return FlashEnter::Acquired;
		case KC_FLASH_BUSY: return FlashEnter::Busy;
		case KC_FLASH_FAULT: return FlashEnter::Fault;
		} return FlashEnter::Fault;
	}
	bool leave(){ return keycore_flash_leave(); }
	Rp2040LayoutEvidence evidence(){ const auto e=keycore_flash_evidence(); return {e.capacity,e.binary_start,e.binary_end,e.reserved_start,e.reserved_end,e.auth_start,e.auth_end,e.marker_start,e.marker_end}; }
	bool read(std::size_t off,std::uint8_t* out,std::size_t size){ return keycore_flash_read(off,out,size); }
	bool erase(std::size_t off,std::size_t size){ return keycore_flash_erase(off,size); }
	bool program(std::size_t off,const std::uint8_t* in,std::size_t size){ return keycore_flash_program(off,in,size); }
};
}
