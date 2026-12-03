#pragma once
#include <cstdint>
#include <limits>
namespace keycore {
enum class HistoryCapacityStatus { Invalid, Overflow, Insufficient, Fits };
struct HistoryCapacityGeometry {
	std::uint32_t imageBytes, entryMetadataBytes, bankMetadataBytes, pageBytes, sectorBytes, reservedBytes;
};
struct HistoryCapacityEstimate {
	HistoryCapacityStatus status=HistoryCapacityStatus::Invalid;
	std::uint32_t payloadBytes=0, journalBytes=0, bankBytes=0, requiredBytes=0, remainingBytes=0;
};
namespace history_capacity_detail {
inline bool add(std::uint32_t a,std::uint32_t b,std::uint32_t& out){ if(b>std::numeric_limits<std::uint32_t>::max()-a){ return false; } out=a+b; return true; }
inline bool multiply(std::uint32_t a,std::uint32_t b,std::uint32_t& out){ if(a && b>std::numeric_limits<std::uint32_t>::max()/a){ return false; } out=a*b; return true; }
inline bool align(std::uint32_t value,std::uint32_t unit,std::uint32_t& out){ const auto remainder=value%unit; if(!remainder){ out=value; return true; } return add(value,unit-remainder,out); }
}
// 履歴とプロファイルを含む全体画像の二重バンク保存を仮定し、予約領域内の最悪容量を算定する。
inline HistoryCapacityEstimate estimateHistoryCapacity(const HistoryCapacityGeometry& g,std::uint32_t history,std::uint32_t profiles){
	using namespace history_capacity_detail;
	if(!profiles || !g.imageBytes || g.pageBytes<4 || !g.sectorBytes || g.sectorBytes%g.pageBytes || g.reservedBytes%g.sectorBytes){ return {}; }
	HistoryCapacityEstimate r;
	r.status=HistoryCapacityStatus::Overflow;
	std::uint32_t count=0, entry=0, payload=0, body=0, journal=0, bank=0, required=0;
	// 既存ジャーナルと同じ12Bのヘッダー/CRCと独立したコミットページを見込む。
	if(!add(history,profiles,count) || !add(g.imageBytes,g.entryMetadataBytes,entry) || !multiply(count,entry,payload) || !add(payload,g.bankMetadataBytes,payload) || !add(payload,12,body) || !align(body,g.pageBytes,body) || !add(body,g.pageBytes,journal) || !align(journal,g.sectorBytes,bank) || !multiply(bank,2,required)){ return r; }
	r.payloadBytes=payload;
	r.journalBytes=journal;
	r.bankBytes=bank;
	r.requiredBytes=required;
	if(required>g.reservedBytes){ r.status=HistoryCapacityStatus::Insufficient; return r; }
	r.remainingBytes=g.reservedBytes-required;
	r.status=HistoryCapacityStatus::Fits;
	return r;
}
}
