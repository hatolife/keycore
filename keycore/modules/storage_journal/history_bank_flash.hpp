#pragma once
#include <history_migration.hpp>
#include <history_resize.hpp>
#include <array>
#include <algorithm>
namespace keycore {
// 実容量・予約済み新旧配置の証拠を毎回供給するDeviceだけを使用する。共有排他とIRQ中の最終許可検査はDeviceの責務とする。
template<std::size_t Page,std::size_t Sector,class Device> class HistoryBankFlash {
	static_assert(Page>=4 && Sector>=Page && Sector%Page==0,"invalid flash geometry");
	Device& device_;
	const std::size_t legacyRequired_,bankBytes_;
	const HistoryCapacityGeometry geometry_;
	const HistoryLimits limits_;
	std::array<std::uint8_t,Page> page_{};
	FlashLayout legacy_{},target_{};
	bool pinned_=false;
	static bool same(FlashRegion a,FlashRegion b){ return a.begin==b.begin && a.end==b.end; }
	static bool same(const FlashLayout& a,const FlashLayout& b){ return a.capacity==b.capacity && a.sector==b.sector && a.page==b.page && same(a.slots[0],b.slots[0]) && same(a.slots[1],b.slots[1]) && same(a.firmware,b.firmware) && same(a.auth,b.auth) && same(a.marker,b.marker); }
	bool layout(FlashLayout& legacy,FlashLayout& target){
		if(!device_.layouts(legacy,target) || geometry_.pageBytes!=Page || geometry_.sectorBytes!=Sector || bankBytes_>std::numeric_limits<std::uint32_t>::max()/2 || geometry_.reservedBytes!=bankBytes_*2){ return false; }
		const auto p=planHistoryMigration(legacy,target,device_.capacity(),legacyRequired_,geometry_,limits_.history,limits_.profiles);
		if(p.status!=HistoryMigrationStatus::Ready || !bankBytes_ || bankBytes_%Sector || p.targetBytes!=2*bankBytes_){ return false; }
		// 同じインスタンスの処理中にバンクの番号や物理配置が変わることを禁止する。
		if(pinned_){ return same(legacy_,legacy) && same(target_,target); }
		legacy_=legacy; target_=target; pinned_=true; return true;
	}
	bool blank(std::size_t address,std::size_t size){
		for(std::size_t off=0;off<size;off+=Page){ if(!device_.read(address+off,page_.data(),Page) || !std::all_of(page_.begin(),page_.end(),[](std::uint8_t v){ return v==0xff; })){ return false; } }
		return true;
	}
	bool readRange(std::size_t address,std::uint8_t* out,std::size_t size){
		while(size){ const auto n=std::min(size,Sector-address%Sector); if(!device_.read(address,out,n)){ return false; } address+=n; out+=n; size-=n; }
		return true;
	}
	bool address(unsigned slot,std::size_t off,std::size_t size,bool old,std::size_t& result){
		FlashLayout legacy{},target{};
		const auto limit=old?legacyRequired_:bankBytes_;
		if(slot>=2 || !size || off>limit || size>limit-off || !layout(legacy,target)){ return false; }
		result=(old?legacy:target).slots[slot].begin+off; return true;
	}
public:
	HistoryBankFlash(Device& device,std::size_t legacyRequired,std::size_t bankBytes,HistoryCapacityGeometry geometry,HistoryLimits limits):device_(device),legacyRequired_(legacyRequired),bankBytes_(bankBytes),geometry_(geometry),limits_(limits){}
	HistoryBankFlash(const HistoryBankFlash&)=delete;
	HistoryBankFlash& operator=(const HistoryBankFlash&)=delete;
	bool read(unsigned slot,std::size_t off,std::uint8_t* out,std::size_t size){ std::size_t a=0; return out && address(slot,off,size,false,a) && readRange(a,out,size); }
	bool readLegacy(unsigned slot,std::size_t off,std::uint8_t* out,std::size_t size){ std::size_t a=0; return out && address(slot,off,size,true,a) && readRange(a,out,size); }
	bool eraseSector(unsigned slot,std::size_t off){
		std::size_t a=0;
		return off%Sector==0 && address(slot,off,Sector,false,a) && device_.erase(a,Sector) && blank(a,Sector);
	}
	bool program(unsigned slot,std::size_t off,const std::uint8_t* in,std::size_t size){
		std::size_t a=0;
		return in && size==Page && off%Page==0 && address(slot,off,size,false,a) && blank(a,size) && device_.program(a,in,size) && device_.read(a,page_.data(),size) && std::equal(page_.begin(),page_.end(),in);
	}
	// 旧保存領域は読み取り専用型で公開する。
	struct LegacyRead {
		HistoryBankFlash& owner;
		bool read(unsigned slot,std::size_t off,std::uint8_t* out,std::size_t size){ return owner.readLegacy(slot,off,out,size); }
	};
	LegacyRead legacy(){ return {*this}; }
};
}
