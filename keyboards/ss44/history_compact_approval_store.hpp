#pragma once
#include "history_compact_runtime.hpp"
#include <history_compact_reserved_service.hpp>
#include <history_complete_configuration_image.hpp>
#include <keymap_store.hpp>
namespace ss44 {
// 旧ストアを置き換えるための内部制御。物理承認とUSB世代の検査は外側のCoordinatorに委ねる。
// 同一ポートの旧ストアとの共存は禁止する。実効承認キー集合はこのインスタンスの寿命中固定する。
template<class MasterType,class Port> class HistoryCompactApprovalStore {
	using Runtime=HistoryCompactRuntimeAdapter<MasterType>;
	using Codec=typename Runtime::Codec;
	using Service=keycore::HistoryCompactReservedService<Codec,256,4096,Port>;
	using View=typename Codec::View;
	using Entry=typename Codec::Entry;
public:
	using R=keycore::HistoryStoreResult;
	using Source=keycore::CompactHistorySource;
	using CompleteImage=keycore::HistoryCompleteConfigurationImage<Codec>;
	using SaveImage=typename CompleteImage::Image;
	using Result=keycore::StagedStoreResult;
private:
	const std::uint64_t reserved_;
	Codec codec_;
	Runtime runtime_;
	Service service_;
	typename Codec::Payload current_{},candidate_{};
	typename Runtime::Workspace saved_{},compare_{};
	keycore::InputExtensionsConfig scratch_{};
	Entry captured_{};
	Source source_=Source::Invalid;
	R state_=R::Idle;
	std::uint32_t revision_=0;
	std::size_t usedBytes_=0;
	bool booted_=false;
	static keycore::HistoryCapacityGeometry geometry(){ return {HistoryRuntime::Codec::ImageBytes,64,32,256,4096,40960}; }
	static const Entry* active(const View& v){ for(std::size_t i=0;i<v.count;++i){ if(v.entries[i].info.active){ return &v.entries[i]; } } return nullptr; }
	R finish(R r){ if(state_==R::CommitUncertain){ return state_; } if(r==R::CommitUncertain){ source_=Source::Invalid; } state_=r; return r; }
	bool capture(){ return runtime_.capture(saved_,reserved_,captured_); }
	bool unchanged(){ return runtime_.matches(captured_,compare_,reserved_); }
	void cache(Source source,const View& view){ source_=source; revision_=view.revision; usedBytes_=view.usedBytes; }
	template<class Guard> bool cleanCommitted(Guard guard){
		View view{}; if(service_.read(current_,scratch_,view,guard)!=source_ || view.revision!=revision_){ return false; }
		const auto* e=active(view); return e && runtime_.matches(*e,compare_,reserved_) && guard();
	}
	// 候補を確定前に検証する。形式変換は現用RAMと同一の場合だけ許可する。
	R prepared(R r,bool inCurrent,bool sameActive){
		if(r!=R::Pending){ return finish(r); }
		if(inCurrent){ candidate_=current_; }
		View view{}; const bool valid=candidate_[3]==1?codec_.viewLegacy(BoardId,geometry(),candidate_,scratch_,view):codec_.decode(BoardId,geometry(),candidate_,scratch_,view);
		const auto* e=active(view);
		if(!valid || !e || (sameActive && !runtime_.matches(*e,compare_,reserved_))){ service_.abort(); return finish(R::Conflict); }
		return finish(R::Pending);
	}
public:
	HistoryCompactApprovalStore(MasterType& master,keycore::DynamicKeymap& map,Port& port,std::uint64_t reserved):reserved_(reserved|ConfigEntryKeys|ConfigApprovalKeys),codec_(map,reserved_),runtime_(master,map),service_(port,codec_,BoardId,geometry()){}
	HistoryCompactApprovalStore(const HistoryCompactApprovalStore&)=delete;
	HistoryCompactApprovalStore& operator=(const HistoryCompactApprovalStore&)=delete;
	bool ready() const{ return booted_ && source_!=Source::Invalid && !service_.faulted(); }
	bool pending() const{ return state_==R::Pending && service_.pending(); }
	R state() const{ return state_; }
	Source source() const{ return source_; }
	std::uint32_t revision() const{ return revision_; }
	std::size_t usedBytes() const{ return usedBytes_; }
	bool restoreAtBoot(){
		if(booted_){ return false; } booted_=true;
		View view{}; const auto source=service_.bootProbe(current_,scratch_,view,{3,3});
		if(source==Source::Invalid){ return false; }
		if(source!=Source::Empty){ const auto* e=active(view); if(!e || !runtime_.restoreAtBoot(*e,reserved_,scratch_)){ return false; } }
		cache(source,view); return true;
	}
	// Managerの通常保存予約では全3種を同じ承認画像に固定する。旧版への暗黙フォールバックはしない。
	bool captureManagerSave(SaveImage& image){
		image.fill(0); Entry entry{};
		return ready() && !pending() && (source_==Source::Empty || source_==Source::CompactV2) && runtime_.capture(compare_,reserved_,entry) && CompleteImage::encode(codec_,BoardId,entry,scratch_,image);
	}
	bool matchesManagerSave(const SaveImage& image){
		Entry entry{}; return ready() && (source_==Source::Empty || source_==Source::CompactV2) && CompleteImage::view(codec_,BoardId,image,scratch_,entry) && runtime_.matches(entry,compare_,reserved_);
	}
	static Result stagedResult(R r){
		switch(r){
		case R::Idle: return Result::Idle;
		case R::Pending: return Result::Pending;
		case R::Saved: return Result::Saved;
		case R::Unchanged: return Result::Unchanged;
		case R::Denied: return Result::Denied;
		case R::Conflict: return Result::Conflict;
		case R::Invalid: return Result::Invalid;
		case R::Aborted: return Result::Aborted;
		case R::CommitUncertain: return Result::CommitUncertain;
		default: return Result::StorageError;
		}
	}
	bool stagedPending() const{ return pending(); }
	Result stagedState() const{ return stagedResult(state_); }
	void abortStagedSave(){ abort(); }
	template<class Guard> Result beginManagerSave(const SaveImage& image,Guard guard){
		if(pending()){ return Result::Busy; }
		if(state_==R::CommitUncertain){ return Result::CommitUncertain; }
		if(!guard() || !matchesManagerSave(image)){ return Result::Conflict; }
		return stagedResult(beginSave(revision_,true,[&](){ return guard() && matchesManagerSave(image); }));
	}
	template<class Guard> Result advanceManagerSave(const SaveImage& image,Guard guard){
		struct NoApply { std::uint32_t now=0; bool allowed=false,remoteReleased=false; };
		// 通常保存ではRAM切替を許可しない。承認画像の変更を全段階で拒否する。
		return stagedResult(advance([&](){ return guard() && matchesManagerSave(image); },[](){ return NoApply{}; }));
	}
	// 通常保存で旧形式を暗黙移行しない。未初期化状態では初回保存を明示承認する。
	template<class Guard> R beginSave(std::uint32_t expected,bool confirmed,Guard guard){
		if(pending()){ return R::Conflict; }
		if(!ready() || !confirmed || !guard()){ return finish(R::Denied); }
		if(revision_!=expected || (source_!=Source::Empty && source_!=Source::CompactV2)){ return finish(R::Conflict); }
		if(!capture()){ return finish(R::Invalid); }
		auto allowed=[&](){ return guard() && unchanged(); };
		if(source_==Source::Empty){ return prepared(service_.beginInitialize(current_,scratch_,{3,3},source_,&captured_,true,allowed),true,true); }
		return prepared(service_.beginActiveSave(current_,candidate_,scratch_,captured_,revision_,allowed),false,true);
	}
	template<class Guard> R beginMigration(std::uint32_t expected,bool confirmed,Guard guard){
		if(pending()){ return R::Conflict; }
		if(!ready() || !confirmed || !guard()){ return finish(R::Denied); }
		if(revision_!=expected || (source_!=Source::Legacy8KiB && source_!=Source::LegacyV1)){ return finish(R::Conflict); }
		if(!capture()){ return finish(R::Invalid); }
		auto allowed=[&](){ return guard() && unchanged(); };
		if(source_==Source::Legacy8KiB){ return prepared(service_.beginInitialize(current_,scratch_,{3,3},source_,nullptr,true,allowed),true,true); }
		return prepared(service_.beginMigration(current_,scratch_,revision_,true,allowed),true,true);
	}
	template<class Guard> R beginDowngrade(std::uint32_t expected,bool confirmed,Guard guard){
		if(pending()){ return R::Conflict; }
		if(!ready() || !confirmed || !guard()){ return finish(R::Denied); }
		if(revision_!=expected || source_!=Source::CompactV2 || !cleanCommitted(guard)){ return finish(R::Conflict); }
		if(!capture()){ return finish(R::Invalid); }
		return prepared(service_.beginDowngrade(current_,scratch_,revision_,true,[&](){ return guard() && unchanged(); }),true,true);
	}
	template<class Guard> R beginEdit(std::uint32_t expected,const keycore::HistoryEditRequest& request,bool confirmed,Guard guard){
		if(pending()){ return R::Conflict; }
		if(!ready() || !confirmed || !guard()){ return finish(R::Denied); }
		if(revision_!=expected || source_!=Source::CompactV2 || !cleanCommitted(guard)){ return finish(R::Conflict); }
		if(!capture()){ return finish(R::Invalid); }
		return prepared(service_.beginEdit(current_,candidate_,scratch_,request,revision_,true,[&](){ return guard() && unchanged(); }),false,false);
	}
	template<class Guard> R beginResize(std::uint32_t expected,keycore::HistoryLimits limits,const std::uint32_t* selected,std::size_t count,bool confirmed,Guard guard){
		if(pending()){ return R::Conflict; }
		if(!ready() || !confirmed || !guard()){ return finish(R::Denied); }
		if(revision_!=expected || source_!=Source::CompactV2 || !cleanCommitted(guard)){ return finish(R::Conflict); }
		if(!capture()){ return finish(R::Invalid); }
		return prepared(service_.beginResize(current_,candidate_,scratch_,limits,selected,count,revision_,true,[&](){ return guard() && unchanged(); }),false,false);
	}
	void abort(){ if(pending()){ service_.abort(); finish(R::Aborted); } }
	// Flash確定後の読戻し・RAM反映に失敗した場合は再起動まで追加操作を禁止する。
	template<class Guard,class Current> R advance(Guard guard,Current evidence){
		if(!pending()){ return state_; }
		auto allowed=[&](){ return guard() && unchanged(); };
		const auto result=service_.advance(allowed);
		if(result!=R::Saved){ return finish(result); }
		View view{}; const auto source=service_.read(current_,scratch_,view,allowed);
		if(source==Source::Invalid || current_!=candidate_ || !allowed()){ return finish(R::CommitUncertain); }
		const auto* e=active(view); if(!e){ return finish(R::CommitUncertain); }
		if(!runtime_.matches(*e,compare_,reserved_)){
			const auto next=evidence();
			if(!next.allowed || !next.remoteReleased || !allowed() || !runtime_.apply(*e,reserved_,scratch_,next.now,next.allowed,next.remoteReleased) || !runtime_.matches(*e,compare_,reserved_) || !guard()){ return finish(R::CommitUncertain); }
		}
		cache(source,view); return finish(R::Saved);
	}
};
}
