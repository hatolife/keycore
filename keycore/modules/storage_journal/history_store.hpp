#pragma once
#include <history_snapshot.hpp>
#include <storage_journal.hpp>
namespace keycore {
enum class HistoryStoreResult { Idle, Pending, Saved, Unchanged, Denied, Conflict, Invalid, StorageError, Aborted, CommitUncertain };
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
	R finish(R state){ state_=state; return state; }
	bool noCommit(){
		std::array<std::uint8_t,Page> marker{};
		for(unsigned s=0;s<2;++s){ if(!backend_.read(s,Journal::slotBytes()-Page,marker.data(),Page) || !std::all_of(marker.begin(),marker.end(),[](std::uint8_t b){ return b==0xff; })){ return false; } }
		return true;
	}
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
		return finish(R::Pending);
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
		return finish(R::Pending);
	}
	void abort(){ if(pending()){ journal_.abortSave(); finish(R::Aborted); } }
	// 1セクターまたは1ページずつ操作し、コミット直前にも最新の許可を検査する。
	template<class Guard> R advance(Guard guard){
		if(!pending()){ return state_; }
		switch(journal_.template advanceSaveSectorized<Sector>(backend_,guard)){
		case JournalSaveStep::Pending: return state_;
		case JournalSaveStep::Saved: return finish(R::Saved);
		case JournalSaveStep::Aborted: return finish(R::Aborted);
		case JournalSaveStep::CommitUncertain: return finish(R::CommitUncertain);
		default: return finish(R::StorageError);
		}
	}
};
}
