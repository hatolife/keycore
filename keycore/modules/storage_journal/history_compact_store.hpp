#pragma once
#include <history_compact_snapshot.hpp>
#include <history_compact_edit.hpp>
#include <history_compact_import.hpp>
#include <history_store.hpp>
namespace keycore {
enum class CompactHistorySource { Invalid, LegacyV1, CompactV2, Empty, Legacy8KiB };
// 既存のジャーナルと作業領域を借用する移行・通常保存入口。旧ストアとの同時利用は禁止する。
// 呼出し側は共有排他・物理承認・接続世代と実効承認キーを保証する。製品からは未接続。
template<class Codec,std::size_t Page,std::size_t Sector,class Backend> class HistoryCompactStore {
public:
	using Payload=typename Codec::Payload;
	using View=typename Codec::View;
	using Entry=typename Codec::Entry;
	using Journal=StorageJournal<std::tuple_size<Payload>::value,Page>;
	using R=HistoryStoreResult;
	using LegacyJournal=StorageJournal<Codec::KeymapSize,Page>;
	using LegacyImage=typename LegacyJournal::Payload;
private:
	Backend& backend_;
	Journal& journal_;
	const Codec& codec_;
	const HistoryCapacityGeometry geometry_;
	const std::uint32_t board_;
	R state_=R::Idle;
	R finish(R r){ state_=r; return r; }
	bool geometryMatches() const{ return geometry_.pageBytes==Page && geometry_.sectorBytes==Sector && geometry_.reservedBytes==2*((Journal::slotBytes()+Sector-1)/Sector)*Sector; }
	bool blocked() const{ return journal_.pending() || state_==R::CommitUncertain || journal_.saveState()==JournalSaveStep::CommitUncertain; }
	template<class Guard> R reserve(const Payload& candidate,Guard guard){
		if(!guard()){ return finish(R::Denied); }
		if(!journal_.beginSave(backend_,candidate)){ return finish(R::StorageError); }
		return finish(R::Pending);
	}
	static bool equalBytes(const std::uint8_t* a,const std::uint8_t* b,std::size_t n){ return !n || std::equal(a,a+n,b); }
	static bool overlaps(const Payload& a,const std::uint8_t* p,std::size_t n){
		if(!p || !n){ return false; }
		const auto x=reinterpret_cast<std::uintptr_t>(a.data()), y=reinterpret_cast<std::uintptr_t>(p);
		return y>=x?y-x<a.size():x-y<n;
	}
public:
	HistoryCompactStore(Backend& backend,Journal& journal,const Codec& codec,std::uint32_t board,HistoryCapacityGeometry geometry):backend_(backend),journal_(journal),codec_(codec),geometry_(geometry),board_(board){}
	HistoryCompactStore(const HistoryCompactStore&)=delete;
	HistoryCompactStore& operator=(const HistoryCompactStore&)=delete;
	R state() const{ return state_; }
	bool pending() const{ return state_==R::Pending && journal_.pending(); }
	// 最新の有効ジャーナルだけを解釈する。意味的な破損時に別バンクや旧8KiBへ戻さない。
	CompactHistorySource load(Payload& image,InputExtensionsConfig& scratch,View& out){
		out={};
		if(blocked() || !geometryMatches() || !journal_.load(backend_,image)){ return CompactHistorySource::Invalid; }
		if(image[3]==1 && codec_.viewLegacy(board_,geometry_,image,scratch,out)){ return CompactHistorySource::LegacyV1; }
		if(image[3]==2 && codec_.decode(board_,geometry_,image,scratch,out)){ return CompactHistorySource::CompactV2; }
		return CompactHistorySource::Invalid;
	}
	// 両バンクが未確定の場合だけ旧8KiBを読む。I/O異常や意味的破損ではフォールバックしない。
	template<class Old> CompactHistorySource probe(LegacyJournal& legacyJournal,Old& old,LegacyImage& keys,Payload& image,InputExtensionsConfig& scratch,HistoryLimits limits,View& out){
		using S=CompactHistorySource; out={};
		if(blocked() || !geometryMatches()){ return S::Invalid; }
		const auto result=journal_.loadStatus(backend_,image);
		if(result==JournalLoadStatus::Valid){
			if(image[3]==1 && codec_.viewLegacy(board_,geometry_,image,scratch,out)){ return S::LegacyV1; }
			if(image[3]==2 && codec_.decode(board_,geometry_,image,scratch,out)){ return S::CompactV2; }
			return S::Invalid;
		}
		if(result!=JournalLoadStatus::Uncommitted){ return S::Invalid; }
		const auto previous=legacyJournal.loadStatus(old,keys);
		if(previous==JournalLoadStatus::Valid){
			if(!codec_.fromLegacyKeymap(board_,geometry_,limits,keys,scratch,image) || !codec_.decode(board_,geometry_,image,scratch,out)){ return S::Invalid; }
			return S::Legacy8KiB;
		}
		if(previous!=JournalLoadStatus::Uncommitted){ return S::Invalid; }
		image.fill(0); return S::Empty;
	}
	// 初期保存と旧8KiB移行を明示的に分ける。旧データを上書きせず、新領域にだけ確定する。
	template<class Old,class Guard> R beginInitialize(LegacyJournal& legacyJournal,Old& old,LegacyImage& keys,Payload& image,InputExtensionsConfig& scratch,HistoryLimits limits,CompactHistorySource expected,const Entry* initial,bool confirmed,Guard guard){
		using S=CompactHistorySource;
		if(blocked()){ return R::Conflict; }
		if(!confirmed || !guard()){ return finish(R::Denied); }
		if(expected!=S::Empty && expected!=S::Legacy8KiB){ return finish(R::Invalid); }
		if(expected==S::Empty){
			if(!initial || !initial->keymap || !initial->dance || initial->danceSize<16 || initial->danceSize>Codec::MaxDanceSize || initial->extensionsSize>InputExtensionsImage::MaxBytes || overlaps(image,initial->keymap,Codec::KeymapSize) || overlaps(image,initial->dance,initial->danceSize) || overlaps(image,initial->extensions,initial->extensionsSize)){ return finish(R::Invalid); }
		}else if(initial){ return finish(R::Invalid); }
		View v{}; const auto source=probe(legacyJournal,old,keys,image,scratch,limits,v);
		if(source==S::Invalid){ return finish(R::StorageError); }
		if(source!=expected){ return finish(R::Conflict); }
		if(source==S::Empty){
			v.board=board_; v.revision=1; v.limits=limits; v.count=1; v.entries[0]=*initial;
			auto& e=v.entries[0]; e.info={1,HistoryEntryKind::Profile,true,false,false}; e.nameLength=0; e.name.fill(0);
			if(!codec_.encode(board_,geometry_,v,scratch,image)){ return finish(R::Invalid); }
		}
		return reserve(image,guard);
	}
	// 旧形式の閲覧とは別の明示操作。承認済み改訂と最新状態が一致する場合のみ予約する。
	template<class Guard> R beginMigration(Payload& image,InputExtensionsConfig& scratch,std::uint32_t expectedRevision,bool confirmed,Guard guard){
		if(blocked()){ return R::Conflict; }
		if(!confirmed || !guard()){ return finish(R::Denied); }
		View v{}; const auto source=load(image,scratch,v);
		if(source==CompactHistorySource::Invalid){ return finish(R::StorageError); }
		if(source!=CompactHistorySource::LegacyV1 || v.revision!=expectedRevision){ return finish(R::Conflict); }
		if(!codec_.migrateLegacyInPlace(board_,geometry_,scratch,image)){ return finish(R::Invalid); }
		return reserve(image,guard);
	}
	// 旧ファームウェアへの復帰は明示承認と改訂照合が必須。拡張画像を捨てて戻す操作は提供しない。
	template<class Guard> R beginDowngrade(Payload& image,InputExtensionsConfig& scratch,std::uint32_t expectedRevision,bool confirmed,Guard guard){
		if(blocked()){ return R::Conflict; }
		if(!confirmed || !guard()){ return finish(R::Denied); }
		View v{}; const auto source=load(image,scratch,v);
		if(source==CompactHistorySource::Invalid){ return finish(R::StorageError); }
		if(source!=CompactHistorySource::CompactV2 || v.revision!=expectedRevision){ return finish(R::Conflict); }
		for(std::size_t i=0;i<v.count;++i){ if(v.entries[i].extensionsSize){ return finish(R::Conflict); } }
		if(!codec_.downgradeInPlace(board_,geometry_,scratch,image)){ return finish(R::Invalid); }
		return reserve(image,guard);
	}
	// 現用設定を更新する。旧画像・保護状態・履歴枠を保持し、超過時は削除せず拒否する。
	// nextは独立した検証候補であり、管理情報は現用エントリから引き継ぐ。
	template<class Guard> R beginActiveSave(Payload& current,Payload& candidate,InputExtensionsConfig& scratch,const Entry& next,std::uint32_t expectedRevision,Guard guard){
		if(blocked()){ return R::Conflict; }
		if(!guard()){ return finish(R::Denied); }
		if(&current==&candidate || !next.keymap || !next.dance || next.danceSize<16 || next.danceSize>Codec::MaxDanceSize || next.extensionsSize>InputExtensionsImage::MaxBytes || (next.extensionsSize!=0)!=bool(next.extensions)){ return finish(R::Invalid); }
		if(overlaps(current,next.keymap,Codec::KeymapSize) || overlaps(current,next.dance,next.danceSize) || overlaps(current,next.extensions,next.extensionsSize)){ return finish(R::Invalid); }
		View v{}; const auto source=load(current,scratch,v);
		if(source==CompactHistorySource::Invalid){ return finish(R::StorageError); }
		if(source!=CompactHistorySource::CompactV2 || v.revision!=expectedRevision){ return finish(R::Conflict); }
		std::size_t active=v.count,history=0; auto lastId=v.revision;
		for(std::size_t i=0;i<v.count;++i){ const auto& e=v.entries[i]; if(e.info.active){ active=i; } if(e.info.kind==HistoryEntryKind::History){ ++history; } lastId=std::max(lastId,e.info.id); }
		if(active==v.count){ return finish(R::Invalid); }
		auto& e=v.entries[active];
		if(e.danceSize==next.danceSize && e.extensionsSize==next.extensionsSize && equalBytes(e.keymap,next.keymap,Codec::KeymapSize) && equalBytes(e.dance,next.dance,e.danceSize) && equalBytes(e.extensions,next.extensions,e.extensionsSize)){ return finish(R::Unchanged); }
		if(e.info.protectedEntry || e.info.recoveryRequired || v.revision==UINT32_MAX){ return finish(R::Conflict); }
		if(v.limits.history){
			if(history>=v.limits.history || v.count>=v.entries.size() || lastId==UINT32_MAX){ return finish(R::Conflict); }
			auto& prior=v.entries[v.count++]; prior=e; prior.info={lastId+1,HistoryEntryKind::History,false,false,false};
		}
		e.keymap=next.keymap; e.dance=next.dance; e.danceSize=next.danceSize; e.extensions=next.extensions; e.extensionsSize=next.extensionsSize; ++v.revision;
		const auto required=codec_.measure(board_,geometry_,v,scratch);
		if(!required){ return finish(R::Invalid); }
		if(required>candidate.size()){ return finish(R::Conflict); }
		if(!codec_.encode(board_,geometry_,v,scratch,candidate)){ return finish(R::Invalid); }
		return reserve(candidate,guard);
	}
	// 上位の単回確認と共有排他を受け取る。候補は最新の確定画像から生成し直す。
	template<class Guard> R beginEdit(Payload& current,Payload& candidate,InputExtensionsConfig& scratch,const HistoryEditRequest& request,std::uint32_t expectedRevision,bool confirmed,Guard guard){
		if(blocked()){ return R::Conflict; }
		if(!confirmed || !guard()){ return finish(R::Denied); }
		View v{}; const auto source=load(current,scratch,v);
		if(source==CompactHistorySource::Invalid){ return finish(R::StorageError); }
		if(source!=CompactHistorySource::CompactV2 || v.revision!=expectedRevision){ return finish(R::Conflict); }
		const auto result=HistoryCompactEdit<Codec>::build(codec_,current,board_,expectedRevision,geometry_,request,scratch,candidate);
		if(result==HistoryEditStatus::Unchanged){ return finish(R::Unchanged); }
		if(result==HistoryEditStatus::Invalid){ return finish(R::Invalid); }
		if(result!=HistoryEditStatus::Ready){ return finish(R::Conflict); }
		return reserve(candidate,guard);
	}
	template<class Guard> R beginResize(Payload& current,Payload& candidate,InputExtensionsConfig& scratch,HistoryLimits requested,const std::uint32_t* selected,std::size_t selectedCount,std::uint32_t expectedRevision,bool confirmed,Guard guard){
		if(blocked()){ return R::Conflict; }
		if(!confirmed || !guard()){ return finish(R::Denied); }
		View v{}; const auto source=load(current,scratch,v);
		if(source==CompactHistorySource::Invalid){ return finish(R::StorageError); }
		if(source!=CompactHistorySource::CompactV2 || v.revision!=expectedRevision){ return finish(R::Conflict); }
		std::size_t used=0; const auto result=HistoryCompactEdit<Codec>::resize(codec_,current,board_,expectedRevision,geometry_,requested,selected,selectedCount,scratch,candidate,used);
		if(result==HistorySnapshotResizeStatus::Unchanged){ return finish(R::Unchanged); }
		if(result==HistorySnapshotResizeStatus::Invalid){ return finish(R::Invalid); }
		if(result!=HistorySnapshotResizeStatus::Ready){ return finish(R::Conflict); }
		return reserve(candidate,guard);
	}
	// 信頼済み復元処理が固定した候補だけを受理する。予約時の全画像を内部ジャーナル領域で照合する。
	template<class Guard> R beginPreparedImport(const Payload& expected,const Payload& candidate,InputExtensionsConfig& scratch,bool confirmed,Guard guard){
		if(blocked()){ return R::Conflict; }
		if(!confirmed || !guard()){ return finish(R::Denied); }
		if(!geometryMatches() || !HistoryCompactImport<Codec>::prepared(codec_,expected,candidate,board_,geometry_,scratch)){ return finish(R::Invalid); }
		if(!journal_.matchesCommitted(backend_,expected)){ return finish(R::Conflict); }
		return reserve(candidate,guard);
	}
	void abort(){ if(pending()){ journal_.abortSave(); finish(R::Aborted); } }
	// 既存の段階的Flash操作を再利用し、各段階とコミット直前の許可を検査する。
	template<class Guard> R advance(Guard guard){
		if(!pending()){ return state_; }
		switch(journal_.template advanceSaveSectorizedPrepared<Sector>(backend_,guard)){
		case JournalSaveStep::Pending: return state_;
		case JournalSaveStep::Saved: return finish(R::Saved);
		case JournalSaveStep::Aborted: return finish(R::Aborted);
		case JournalSaveStep::CommitUncertain: return finish(R::CommitUncertain);
		default: return finish(R::StorageError);
		}
	}
};
}
