#pragma once
#include <history_snapshot.hpp>
#include <storage_journal.hpp>
namespace keycore {
enum class HistoryStoreResult { Idle, Pending, Saved, Unchanged, Denied, Conflict, Invalid, StorageError, Aborted, CommitUncertain };
enum class HistoryBootSource { Invalid, Empty, Legacy, Current };
// 新旧領域の非重複、単独所有、共有Flash排他、物理許可は呼出し側が毎回保証する。
template<class Snapshot,std::size_t Page,std::size_t Sector,class Backend,std::size_t LegacyImageBytes=std::tuple_size<typename Snapshot::Image>::value> class HistoryStore {
public:
	using Payload=typename Snapshot::Payload;
	using LegacyJournal=StorageJournal<LegacyImageBytes,Page>;
	using LegacyImage=typename LegacyJournal::Payload;
	using Journal=StorageJournal<std::tuple_size<Payload>::value,Page>;
	using R=HistoryStoreResult;
private:
	Backend& backend_;
	Journal journal_;
	Payload current_{};
	R state_=R::Idle;
	bool prepared_=false;
	R finish(R state){ state_=state; return state; }
	template<class B> static bool noMarker(B& b,std::size_t slotBytes){
		std::array<std::uint8_t,Page> marker{};
		for(unsigned s=0;s<2;++s){ if(!b.read(s,slotBytes-Page,marker.data(),Page) || !std::all_of(marker.begin(),marker.end(),[](std::uint8_t v){ return v==0xff; })){ return false; } }
		return true;
	}
	bool noCommit(){ return noMarker(backend_,Journal::slotBytes()); }
	static bool geometryMatches(const HistoryCapacityGeometry& g){ return g.pageBytes==Page && g.sectorBytes==Sector && g.reservedBytes==2*bankBytes(); }
public:
	explicit HistoryStore(Backend& backend):backend_(backend){}
	HistoryStore(const HistoryStore&)=delete;
	HistoryStore& operator=(const HistoryStore&)=delete;
	R state() const{ return state_; }
	bool pending() const{ return journal_.pending(); }
	static constexpr std::size_t bankBytes(){ return ((Journal::slotBytes()+Sector-1)/Sector)*Sector; }
	// コミット済み新形式を読み取る。破損した新形式から旧形式へ自動で戻さない。
	template<class Validator> bool load(Snapshot& out,std::uint32_t board,const HistoryCapacityGeometry& g,Validator validator){
		return geometryMatches(g) && !pending() && journal_.load(backend_,current_) && out.decode(current_,board,g,validator);
	}
	// 新形式が優先。コミット痕跡のある破損・I/O異常では旧形式へ戻さない。
	template<class LegacyBackend,class Validator,class Converter> HistoryBootSource probe(LegacyJournal& legacyJournal,LegacyBackend& legacy,Snapshot& scratch,LegacyImage& image,std::uint32_t board,HistoryLimits limits,const HistoryCapacityGeometry& g,Validator validator,Converter convert){
		using S=HistoryBootSource;
		if(pending() || !geometryMatches(g)){ return S::Invalid; }
		if(load(scratch,board,g,validator)){ return S::Current; }
		if(!noCommit()){ return S::Invalid; }
		if(legacyJournal.load(legacy,image)){
			if(scratch.importConvertedLegacy(image,board,limits,g,convert,validator)){ return S::Legacy; }
			return S::Invalid;
		}
		if(!noMarker(legacy,LegacyJournal::slotBytes())){ return S::Invalid; }
		scratch.board=0; scratch.revision=0; scratch.count=0; scratch.limits=limits;
		return S::Empty;
	}
	// 明示保存の候補を現用プロファイルに適用し、前の確定画像を履歴へ追加する。
	// 履歴枠不足では削除せずConflictを返す。初回保存も旧領域には書き込まない。
	template<class LegacyBackend,class Validator,class Converter,class Guard> R beginActiveSave(LegacyJournal& legacyJournal,LegacyBackend& legacy,Snapshot& scratch,LegacyImage& old,const typename Snapshot::Image& image,std::uint32_t board,HistoryLimits limits,HistoryBootSource expected,std::uint32_t revision,const HistoryCapacityGeometry& g,Validator validator,Converter convert,Guard guard){
		using S=HistoryBootSource;
		if(pending() || state_==R::CommitUncertain){ return R::Conflict; }
		if(!guard()){ return finish(R::Denied); }
		if(!validator(board,image.data(),image.size())){ return finish(R::Invalid); }
		const auto source=probe(legacyJournal,legacy,scratch,old,board,limits,g,validator,convert);
		if(source==S::Invalid){ return finish(R::StorageError); }
		if(source!=expected || scratch.revision!=revision){ return finish(R::Conflict); }
		if(source==S::Empty){
			if(!scratch.importConvertedLegacy(image,board,limits,g,[](std::uint32_t,const typename Snapshot::Image& in,typename Snapshot::Image& out){ out=in; return true; },validator)){ return finish(R::Invalid); }
		}else{
			std::size_t active=scratch.count,history=0;
			std::uint32_t lastId=scratch.revision;
			for(std::size_t i=0;i<scratch.count;++i){
				const auto& e=scratch.entries[i];
				if(e.info.active){ active=i; }
				if(e.info.kind==HistoryEntryKind::History){ ++history; }
				if(e.info.id>lastId){ lastId=e.info.id; }
			}
			if(active==scratch.count){ return finish(R::Invalid); }
			auto& e=scratch.entries[active];
			if(e.image==image){ if(source==S::Current){ return finish(R::Unchanged); } }
			else{
				if(e.info.protectedEntry || e.info.recoveryRequired || scratch.revision==UINT32_MAX){ return finish(R::Conflict); }
				if(scratch.limits.history){
					if(history>=scratch.limits.history || scratch.count>=scratch.entries.size() || lastId==UINT32_MAX){ return finish(R::Conflict); }
					auto& prior=scratch.entries[scratch.count++];
					prior.info={lastId+1,HistoryEntryKind::History,false,false,false}; prior.nameLength=e.nameLength; prior.name=e.name; prior.image=e.image;
				}
				e.image=image; ++scratch.revision;
			}
		}
		if(!scratch.encode(current_,board,g,validator)){ return finish(R::Invalid); }
		// ここまでとbeginSaveは読取り/RAM処理のみ。時間のかかる準備後の古い走査証拠で物理操作を行わない。
		// 最初の消去は別の外側タスクで新しい入力停止・USB証拠・許可を取得してからadvanceする。
		if(!journal_.beginSave(backend_,current_)){ return finish(R::StorageError); }
		prepared_=true; return finish(R::Pending);
	}
	// 旧領域は読み取り専用。新領域にコミット痕跡がない場合のみ、明示移行を予約する。
	template<class LegacyBackend,class Validator,class Converter,class Guard> R beginMigrationConverted(LegacyJournal& legacyJournal,LegacyBackend& legacy,Snapshot& scratch,LegacyImage& image,std::uint32_t board,HistoryLimits limits,const HistoryCapacityGeometry& g,Validator validator,Converter convert,Guard guard){
		if(pending() || state_==R::CommitUncertain){ return R::Conflict; }
		if(!guard()){ return finish(R::Denied); }
		if(!geometryMatches(g)){ return finish(R::Invalid); }
		if(!noCommit()){ return finish(R::Conflict); }
		if(!legacyJournal.load(legacy,image)){ return finish(R::StorageError); }
		if(!scratch.importConvertedLegacy(image,board,limits,g,convert,validator) || !scratch.encode(current_,board,g,validator)){ return finish(R::Invalid); }
		if(!guard()){ return finish(R::Denied); }
		if(!journal_.beginSave(backend_,current_)){ return finish(R::StorageError); }
		prepared_=false; return finish(R::Pending);
	}
	// 同じ画像長を使用する既存の移行APIを維持する。
	template<class LegacyBackend,class Validator,class Guard> R beginMigration(LegacyJournal& legacyJournal,LegacyBackend& legacy,Snapshot& scratch,std::uint32_t board,HistoryLimits limits,const HistoryCapacityGeometry& g,Validator validator,Guard guard){
		static_assert(LegacyImageBytes==std::tuple_size<typename Snapshot::Image>::value,"legacy conversion required");
		LegacyImage image{};
		return beginMigrationConverted(legacyJournal,legacy,scratch,image,board,limits,g,validator,[](std::uint32_t,const LegacyImage& old,typename Snapshot::Image& next){ next=old; return true; },guard);
	}
	// 信頼済みの確認処理が生成した候補を現在の永続画像と比較し、次の改訂だけを受理する。
	template<class Validator,class Guard> R beginUpdate(const Payload& expected,const Payload& candidate,Snapshot& scratch,std::uint32_t board,const HistoryCapacityGeometry& g,Validator validator,Guard guard){
		if(pending() || state_==R::CommitUncertain){ return R::Conflict; }
		if(!guard()){ return finish(R::Denied); }
		if(!geometryMatches(g)){ return finish(R::Invalid); }
		if(!journal_.load(backend_,current_) || !scratch.decode(current_,board,g,validator)){ return finish(R::StorageError); }
		if(expected!=current_){ return finish(R::Conflict); }
		if(expected==candidate){ return finish(R::Unchanged); }
		const auto revision=scratch.revision;
		if(revision==0xffffffffu || !scratch.decode(candidate,board,g,validator) || scratch.revision!=revision+1){ return finish(R::Invalid); }
		if(!guard()){ return finish(R::Denied); }
		if(!journal_.beginSave(backend_,candidate)){ return finish(R::StorageError); }
		prepared_=false; return finish(R::Pending);
	}
	// 共有排他区間内でのみ使用する。コールバックは現在画像を変更・保持せず、ストアへ再入しない。
	template<class Validator,class Inspect> bool inspectCommitted(Snapshot& scratch,std::uint32_t board,const HistoryCapacityGeometry& g,Validator validator,Inspect inspect){
		return state_!=R::CommitUncertain && load(scratch,board,g,validator) && inspect(static_cast<const Payload&>(current_));
	}
	// 同じ排他区間で読み込んだ画像から候補を生成し、既存バッファを使って保存予約する。
	// Generateは現在画像を変更せず、別領域の候補を返す。候補はbeginSave完了まで有効とする。
	template<class Validator,class Guard,class Generate> R beginGeneratedUpdate(Snapshot& scratch,std::uint32_t board,const HistoryCapacityGeometry& g,Validator validator,Guard guard,Generate generate){
		if(pending() || state_==R::CommitUncertain){ return R::Conflict; }
		if(!guard()){ return finish(R::Denied); }
		if(!load(scratch,board,g,validator)){ return finish(R::StorageError); }
		const auto revision=scratch.revision;
		const auto* candidate=generate(static_cast<const Payload&>(current_));
		if(!candidate || candidate==&current_ || *candidate==current_){ return finish(R::Conflict); }
		if(revision==UINT32_MAX || !scratch.decode(*candidate,board,g,validator) || scratch.revision!=revision+1){ return finish(R::Invalid); }
		if(!guard()){ return finish(R::Denied); }
		if(!journal_.beginSave(backend_,*candidate)){ return finish(R::StorageError); }
		prepared_=true; return finish(R::Pending);
	}
	void abort(){ if(pending()){ journal_.abortSave(); finish(R::Aborted); } }
	// 1セクターまたは1ページずつ操作し、コミット直前にも最新の許可を検査する。
	template<class Guard> R advance(Guard guard){
		if(!pending()){ return state_; }
		auto result=JournalSaveStep::Failed;
		if(prepared_){ result=journal_.template advanceSaveSectorizedPrepared<Sector>(backend_,guard); }
		else{ result=journal_.template advanceSaveSectorized<Sector>(backend_,guard); }
		switch(result){
		case JournalSaveStep::Pending: return state_;
		case JournalSaveStep::Saved: return finish(R::Saved);
		case JournalSaveStep::Aborted: return finish(R::Aborted);
		case JournalSaveStep::CommitUncertain: return finish(R::CommitUncertain);
		default: return finish(R::StorageError);
		}
	}
};
}
