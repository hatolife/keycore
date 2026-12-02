#pragma once
#include <keymap_store.hpp>
#include <reserved_flash.hpp>
namespace keycore {
// 保存全体を一度の共有排他区間に置く。起動時復元はStartupRestoreの責務とする。
template<std::size_t Actions,class Port> class ReservedKeymapStore {
	using Flash=ReservedFlash<Port>;
	using Store=KeymapStore<Actions,256,Flash>;
	Flash flash_;
	Store store_;
public:
	ReservedKeymapStore(Port& port,std::uint32_t board):flash_(port,Store::slotBytes()),store_(flash_,board){}
	ReservedKeymapStore(const ReservedKeymapStore&)=delete;
	ReservedKeymapStore& operator=(const ReservedKeymapStore&)=delete;
	bool faulted() const{ return flash_.faulted(); }
	StoreResult save(const DynamicKeymap& map,bool allowed,bool idle){
		if(!allowed){ return StoreResult::Denied; }
		if(!idle){ return StoreResult::Busy; }
		StoreResult result=StoreResult::StorageError;
		const auto run=flash_.run([&](Flash&){ result=store_.save(map,true,true); return true; });
		// 排他解除失敗やI/O異常は内部ストアの成功結果より優先する。
		switch(run){
		case FlashRun::Ok: return result;
		case FlashRun::Busy: return StoreResult::Busy;
		case FlashRun::Invalid: return StoreResult::Invalid;
		case FlashRun::Failed:
		case FlashRun::Fault: return StoreResult::StorageError;
		}
		return StoreResult::StorageError;
	}
};
}
