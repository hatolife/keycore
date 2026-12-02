#pragma once
#include <storage_journal.hpp>
namespace keycore {
enum class StoreResult { Ok, Unchanged, Denied, Busy, Invalid, StorageError };
// KCKMの内容をボードIDとキー数で検証し、認証情報にはアクセスしない。
template<std::size_t Actions,std::size_t Page,class Backend> class KeymapStore {
	static_assert(Actions>0,"invalid keymap geometry");
	using Journal=StorageJournal<16+4*Actions,Page>;
	Backend& backend_;
	const std::uint32_t board_;
	Journal journal_;
	typename Journal::Payload image_{}, previous_{};
public:
	KeymapStore(Backend& backend,std::uint32_t board):backend_(backend),board_(board){}
	KeymapStore(const KeymapStore&)=delete;
	KeymapStore& operator=(const KeymapStore&)=delete;
	static constexpr std::size_t slotBytes(){ return Journal::slotBytes(); }
	// 起動時にだけ呼び、読めない設定で既定キーマップを部分的に上書きしない。
	bool restore(DynamicKeymap& map){ return board_ && journal_.load(backend_,image_) && loadKeymap(map,board_,image_.data(),image_.size()); }
	// 変更のない設定は再消去しない。承認と入力停止の判定は信頼できる呼び出し側が行う。
	StoreResult save(const DynamicKeymap& map,bool allowed,bool idle){
		if(!allowed){ return StoreResult::Denied; }
		if(!idle){ return StoreResult::Busy; }
		if(!board_ || !saveKeymap(map,board_,image_.data(),image_.size())){ return StoreResult::Invalid; }
		if(journal_.load(backend_,previous_) && previous_==image_){ return StoreResult::Unchanged; }
		if(!journal_.save(backend_,image_)){ return StoreResult::StorageError; }
		return StoreResult::Ok;
	}
};
}
