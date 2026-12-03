#pragma once
#include <storage_journal.hpp>
namespace keycore {
enum class StoreResult { Ok, Unchanged, Denied, Busy, Invalid, StorageError };
enum class StagedStoreResult { Idle, Pending, Saved, Unchanged, Denied, Busy, Invalid, StorageError, Aborted, Conflict, CommitUncertain };
// KCKMの内容をボードIDとキー数で検証し、認証情報にはアクセスしない。
template<std::size_t Actions,std::size_t Page,class Backend> class KeymapStore {
	static_assert(Actions>0,"invalid keymap geometry");
	using Journal=StorageJournal<16+4*Actions,Page>;
	Backend& backend_;
	const std::uint32_t board_;
	Journal journal_;
	typename Journal::Payload image_{}, previous_{};
	StagedStoreResult state_=StagedStoreResult::Idle;
	StagedStoreResult finish(StagedStoreResult result){ state_=result; return result; }
public:
	KeymapStore(Backend& backend,std::uint32_t board):backend_(backend),board_(board){}
	KeymapStore(const KeymapStore&)=delete;
	KeymapStore& operator=(const KeymapStore&)=delete;
	static constexpr std::size_t slotBytes(){ return Journal::slotBytes(); }
	bool pending() const{ return journal_.pending(); }
	StagedStoreResult stagedState() const{ return state_; }
	// 保存対象を固定する。予約時はFlashを変更しない。
	StagedStoreResult beginSave(const DynamicKeymap& map,bool allowed,bool idle){
		if(pending()){ return StagedStoreResult::Busy; }
		if(!allowed){ return finish(StagedStoreResult::Denied); }
		if(!idle){ return finish(StagedStoreResult::Busy); }
		if(!board_ || !saveKeymap(map,board_,image_.data(),image_.size())){ return finish(StagedStoreResult::Invalid); }
		if(journal_.load(backend_,previous_) && previous_==image_){ return finish(StagedStoreResult::Unchanged); }
		if(!journal_.beginSave(backend_,image_)){ return finish(StagedStoreResult::StorageError); }
		return finish(StagedStoreResult::Pending);
	}
	void abortSave(){ if(pending()){ journal_.abortSave(); finish(StagedStoreResult::Aborted); } }
	// 各ステップとコミット直前にRAM設定の一致を検査してから、最新の物理許可を確認する。
	template<class Guard> StagedStoreResult advanceSave(const DynamicKeymap& map,Guard guard){
		if(!pending()){ return state_; }
		bool conflict=false;
		const auto result=journal_.advanceSave(backend_,[&](){
			if(!saveKeymap(map,board_,previous_.data(),previous_.size()) || previous_!=image_){ conflict=true; return false; }
			return guard();
		});
		switch(result){
		case JournalSaveStep::Pending: return state_;
		case JournalSaveStep::Saved: return finish(StagedStoreResult::Saved);
		case JournalSaveStep::Aborted: if(conflict){ return finish(StagedStoreResult::Conflict); } return finish(StagedStoreResult::Aborted);
		case JournalSaveStep::CommitUncertain: return finish(StagedStoreResult::CommitUncertain);
		default: return finish(StagedStoreResult::StorageError);
		}
	}
	// 起動時にだけ呼び、読めない設定で既定キーマップを部分的に上書きしない。
	bool restore(DynamicKeymap& map){ return board_ && journal_.load(backend_,image_) && loadKeymap(map,board_,image_.data(),image_.size()); }
	// 変更のない設定は再消去しない。承認と入力停止の判定は信頼できる呼び出し側が行う。
	StoreResult save(const DynamicKeymap& map,bool allowed,bool idle){
		if(pending()){ return StoreResult::Busy; }
		if(!allowed){ return StoreResult::Denied; }
		if(!idle){ return StoreResult::Busy; }
		if(!board_ || !saveKeymap(map,board_,image_.data(),image_.size())){ return StoreResult::Invalid; }
		if(journal_.load(backend_,previous_) && previous_==image_){ return StoreResult::Unchanged; }
		if(!journal_.save(backend_,image_)){ return StoreResult::StorageError; }
		return StoreResult::Ok;
	}
};
}
