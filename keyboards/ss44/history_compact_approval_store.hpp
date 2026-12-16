#pragma once
#include "history_compact_runtime.hpp"
#include <history_compact_reserved_service.hpp>
#include <history_complete_configuration_image.hpp>
#include <history_compact_backup_entry.hpp>
#include <keymap_store.hpp>
#include <history_manager.hpp>
#include <configuration.hpp>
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
	using Backup=keycore::HistoryCompactBackupEntry<Codec>;
	using CommittedEntry=typename Backup::Bytes;
	using HistoryPayload=typename Codec::Payload;
	using Import=keycore::HistoryCompactImport<Codec>;
	using ImportStatus=keycore::HistoryImportStatus;
	struct ImportPreview {
		std::uint32_t revision=0;
		keycore::HistoryLimits beforeLimits{},afterLimits{};
		std::size_t beforeBytes=0,afterBytes=0,beforeCount=0,afterCount=0;
		std::array<keycore::HistoryManagerEntry,10> before{},after{};
	};
	using Result=keycore::StagedStoreResult;
	using HistoryView=keycore::HistoryManagerView<View>;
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
	std::uint64_t device_=0;
	std::size_t usedBytes_=0;
	bool booted_=false,historyOperation_=false,resizing_=false,importing_=false,importWriting_=false;
	std::uint64_t serial_=0,proposal_=0,expanded_=0;
	keycore::HistoryResizeContext context_{};
	keycore::HistoryEditRequest edit_{};
	keycore::HistoryLimits limits_{},requested_{};
	std::array<std::uint32_t,10> selected_{};
	std::size_t selectedCount_=0,committedCount_=0;
	std::array<keycore::HistoryManagerEntry,10> committed_{};
	static keycore::HistoryCapacityGeometry geometry(){ return {HistoryRuntime::Codec::ImageBytes,64,32,256,4096,40960}; }
	static const Entry* active(const View& v){ for(std::size_t i=0;i<v.count;++i){ if(v.entries[i].info.active){ return &v.entries[i]; } } return nullptr; }
	void wipeCandidate(){ volatile std::uint8_t* p=candidate_.data(); for(std::size_t i=0;i<candidate_.size();++i){ p[i]=0; } }
	R finish(R r){
		if(importWriting_ && r!=R::Pending){ wipeCandidate(); importWriting_=false; }
		if(state_==R::CommitUncertain){ return state_; } if(r==R::CommitUncertain){ source_=Source::Invalid; } state_=r; return r;
	}
	bool capture(){ return runtime_.capture(saved_,reserved_,captured_); }
	bool unchanged(){ return runtime_.matches(captured_,compare_,reserved_); }
	void cache(Source source,const View& view){
		source_=source; revision_=view.revision; usedBytes_=view.usedBytes; limits_=view.limits; if(source==Source::Empty){ limits_={3,3}; } committedCount_=view.count;
		for(std::size_t i=0;i<view.count;++i){ const auto& e=view.entries[i]; committed_[i]={e.info,e.nameLength,e.name}; }
	}
	bool matchesContext(keycore::HistoryResizeContext c) const{ return ready() && !pending() && c.device==device_ && c.session && c.revision==revision_; }
	bool validContext(keycore::HistoryResizeContext c) const{ return matchesContext(c) && source_==Source::CompactV2; }
	static bool formatEdit(const keycore::HistoryEditRequest& r){ return r.kind==keycore::HistoryEditKind::MigrateFormat || r.kind==keycore::HistoryEditKind::DowngradeFormat; }
	// 全確定画像と現用RAMの一致、変換可能な形式、明示要求の正規形を検査する。
	template<class Guard> bool checkFormatBase(keycore::HistoryResizeContext c,const keycore::HistoryEditRequest& r,Guard guard){
		using K=keycore::HistoryEditKind;
		if(!matchesContext(c) || !formatEdit(r) || r.id || r.evict || r.protection || r.nameLength || !keycore::history_edit_detail::validName(r) || revision_==UINT32_MAX || !guard()){ return false; }
		if(r.kind==K::MigrateFormat && source_!=Source::Legacy8KiB && source_!=Source::LegacyV1){ return false; }
		if(r.kind==K::DowngradeFormat && source_!=Source::CompactV2){ return false; }
		View view{}; if(service_.readProbe(current_,scratch_,view,{3,3},guard)!=source_ || view.revision!=revision_){ return false; }
		if(r.kind==K::DowngradeFormat){ for(std::size_t i=0;i<view.count;++i){ if(view.entries[i].extensionsSize){ return false; } } }
		const auto* e=active(view); return e && runtime_.matches(*e,compare_,reserved_) && guard();
	}
	static bool same(keycore::HistoryResizeContext a,keycore::HistoryResizeContext b){ return a.device==b.device && a.session==b.session && a.revision==b.revision; }
	static bool same(const keycore::HistoryEditRequest& a,const keycore::HistoryEditRequest& b){ return a.kind==b.kind && a.id==b.id && a.evict==b.evict && a.protection==b.protection && a.nameLength==b.nameLength && a.name==b.name; }
	void clearProposal(){ if(importing_){ wipeCandidate(); } proposal_=expanded_=0; resizing_=importing_=false; }
	bool reserveProposal(keycore::HistoryResizeContext c){ if(serial_==UINT64_MAX){ return false; } context_=c; candidate_=current_; proposal_=++serial_; return true; }
	template<class Guard> bool checkProposal(keycore::HistoryResizeContext c,Guard guard){ return validContext(c) && guard() && cleanCommitted(guard) && current_==candidate_; }
	template<class Guard> bool cleanCommitted(Guard guard){
		View view{}; if(service_.read(current_,scratch_,view,guard)!=source_ || view.revision!=revision_){ return false; }
		const auto* e=active(view); return e && runtime_.matches(*e,compare_,reserved_) && guard();
	}
	// 復元対象と確定画像を既存の2領域に固定し、予約後に入力画像を再受信しない。
	template<class Guard,class Generate> ImportStatus prepareImport(keycore::HistoryResizeContext c,ImportPreview& preview,std::uint64_t& id,Guard guard,Generate generate){
		using I=ImportStatus; preview={}; id=0;
		if(proposal_ || !validContext(c) || serial_==UINT64_MAX || !guard() || !cleanCommitted(guard)){ return I::Conflict; }
		const auto result=generate();
		if(result!=I::Ready){ wipeCandidate(); return result; }
		View v{};
		if(!codec_.decode(BoardId,geometry(),candidate_,scratch_,v) || !guard()){ wipeCandidate(); return I::Conflict; }
		preview.revision=revision_; preview.beforeLimits=limits_; preview.afterLimits=v.limits; preview.beforeBytes=usedBytes_; preview.afterBytes=v.usedBytes;
		preview.beforeCount=committedCount_; preview.afterCount=v.count; std::copy_n(committed_.begin(),committedCount_,preview.before.begin());
		for(std::size_t i=0;i<v.count;++i){ const auto& e=v.entries[i]; preview.after[i]={e.info,e.nameLength,e.name}; }
		context_=c; proposal_=++serial_; importing_=true; id=proposal_; return I::Ready;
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
	bool restoreAtBoot(std::uint64_t device=BoardId){
		if(booted_ || !device){ return false; } booted_=true; device_=device;
		View view{}; const auto source=service_.bootProbe(current_,scratch_,view,{3,3});
		if(source==Source::Invalid){ return false; }
		if(source!=Source::Empty){ const auto* e=active(view); if(!e || !runtime_.restoreAtBoot(*e,reserved_,scratch_)){ return false; } }
		cache(source,view); return true;
	}
	// 予約キー変更専用。共有Coordinatorが排他・操作別認証を保持する。履歴側では画像の再解釈・書換えをしない。
	bool usesReservation(std::uint64_t mask) const{ return ready() && reserved_==(mask|ConfigEntryKeys|ConfigApprovalKeys); }
	template<class Guard> std::uint64_t reserveExpansion(keycore::HistoryResizeContext c,std::uint64_t before,std::uint64_t after,Guard guard){
		const auto expanded=after|ConfigEntryKeys|ConfigApprovalKeys;
		if(!usesReservation(before) || (after&~std::uint64_t(ConfigAllowedKeys)) || expanded==reserved_ || (reserved_&~expanded) ||
			proposal_ || !validContext(c) || !guard() || !cleanCommitted(guard) ||
			!runtime_.compatibleReservation(current_,geometry(),expanded,scratch_) || !guard() || !reserveProposal(c)){ return 0; }
		expanded_=expanded; return proposal_;
	}
	void cancelExpansion(std::uint64_t id){ if(id && id==proposal_ && expanded_){ clearProposal(); } }
	// これ以降は保存の成否を問わず、真正な方針から予約集合を選び直して再起動するまでこの履歴を使わせない。
	template<class Guard> bool retireForExpansion(keycore::HistoryResizeContext c,std::uint64_t id,std::uint64_t after,Guard guard){
		if(!id || id!=proposal_ || !expanded_){ return false; }
		const bool ok=expanded_==(after|ConfigEntryKeys|ConfigApprovalKeys) && same(context_,c) &&
			checkProposal(c,guard) && runtime_.compatibleReservation(current_,geometry(),expanded_,scratch_) && guard();
		clearProposal(); if(ok){ source_=Source::Invalid; } return ok;
	}
	// Managerの通常保存予約では全3種を同じ承認画像に固定する。旧版への暗黙フォールバックはしない。
	bool captureManagerSave(SaveImage& image){
		image.fill(0); Entry entry{};
		return ready() && !pending() && !proposal_ && (source_==Source::Empty || source_==Source::CompactV2) && runtime_.capture(compare_,reserved_,entry) && CompleteImage::encode(codec_,BoardId,entry,scratch_,image);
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
		if(pending() || proposal_){ return R::Conflict; }
		if(!ready() || !confirmed || !guard()){ return finish(R::Denied); }
		if(revision_!=expected || (source_!=Source::Empty && source_!=Source::CompactV2)){ return finish(R::Conflict); }
		if(!capture()){ return finish(R::Invalid); }
		auto allowed=[&](){ return guard() && unchanged(); };
		if(source_==Source::Empty){ return prepared(service_.beginInitialize(current_,scratch_,{3,3},source_,&captured_,true,allowed),true,true); }
		return prepared(service_.beginActiveSave(current_,candidate_,scratch_,captured_,revision_,allowed),false,true);
	}
	template<class Guard> R beginMigration(std::uint32_t expected,bool confirmed,Guard guard){
		if(pending() || proposal_){ return R::Conflict; }
		if(!ready() || !confirmed || !guard()){ return finish(R::Denied); }
		if(revision_!=expected || (source_!=Source::Legacy8KiB && source_!=Source::LegacyV1)){ return finish(R::Conflict); }
		if(!capture()){ return finish(R::Invalid); }
		auto allowed=[&](){ return guard() && unchanged(); };
		if(source_==Source::Legacy8KiB){ return prepared(service_.beginInitialize(current_,scratch_,{3,3},source_,nullptr,true,allowed),true,true); }
		return prepared(service_.beginMigration(current_,scratch_,revision_,true,allowed),true,true);
	}
	template<class Guard> R beginDowngrade(std::uint32_t expected,bool confirmed,Guard guard){
		if(pending() || proposal_){ return R::Conflict; }
		if(!ready() || !confirmed || !guard()){ return finish(R::Denied); }
		if(revision_!=expected || source_!=Source::CompactV2 || !cleanCommitted(guard)){ return finish(R::Conflict); }
		if(!capture()){ return finish(R::Invalid); }
		return prepared(service_.beginDowngrade(current_,scratch_,revision_,true,[&](){ return guard() && unchanged(); }),true,true);
	}
	template<class Guard> R beginEdit(std::uint32_t expected,const keycore::HistoryEditRequest& request,bool confirmed,Guard guard){
		if(pending() || proposal_){ return R::Conflict; }
		if(!ready() || !confirmed || !guard()){ return finish(R::Denied); }
		if(revision_!=expected || source_!=Source::CompactV2 || !cleanCommitted(guard)){ return finish(R::Conflict); }
		if(!capture()){ return finish(R::Invalid); }
		return prepared(service_.beginEdit(current_,candidate_,scratch_,request,revision_,true,[&](){ return guard() && unchanged(); }),false,false);
	}
	template<class Guard> R beginResize(std::uint32_t expected,keycore::HistoryLimits limits,const std::uint32_t* selected,std::size_t count,bool confirmed,Guard guard){
		if(pending() || proposal_){ return R::Conflict; }
		if(!ready() || !confirmed || !guard()){ return finish(R::Denied); }
		if(revision_!=expected || source_!=Source::CompactV2 || !cleanCommitted(guard)){ return finish(R::Conflict); }
		if(!capture()){ return finish(R::Invalid); }
		return prepared(service_.beginResize(current_,candidate_,scratch_,limits,selected,count,revision_,true,[&](){ return guard() && unchanged(); }),false,false);
	}
	// 確定済みのメタデータだけを既存Managerの診断形式で返す。
	void diagnostic(keycore::ConfigPacket& response) const{
		response[4]=0;
		if(source_==Source::Empty){ response[4]=1; }else if(source_==Source::Legacy8KiB){ response[4]=6; }else if(source_==Source::CompactV2){ response[4]=5; }else if(source_==Source::LegacyV1){ response[4]=4; }
		response[5]=static_cast<std::uint8_t>(limits_.history); response[6]=static_cast<std::uint8_t>(limits_.profiles); response[7]=response[8]=0;
		for(std::size_t i=0;i<committedCount_;++i){ if(committed_[i].info.kind==keycore::HistoryEntryKind::History){ ++response[7]; }else{ ++response[8]; } }
		response[9]=ready(); response[10]=10; response[11]=48; keycore::imageWrite32(response.data()+12,revision_);
	}
	// op23は可変長形式の確定済み実バイト数を返す。候補の使用量は含めない。
	std::uint8_t capacityDiagnostic(const keycore::ConfigPacket& request,keycore::ConfigPacket& response) const{
		if(!ready() || source_!=Source::CompactV2){ return 4; }
		if(keycore::imageRead32(request.data()+4)!=revision_){ return 7; }
		for(std::size_t i=8;i<request.size();++i){ if(request[i]){ return 2; } }
		keycore::imageWrite32(response.data()+4,revision_); keycore::imageWrite32(response.data()+8,static_cast<std::uint32_t>(usedBytes_)); keycore::imageWrite32(response.data()+12,std::tuple_size<typename Codec::Payload>::value); return 0;
	}
	std::uint8_t entryDiagnostic(const keycore::ConfigPacket& request,keycore::ConfigPacket& response) const{
		if(!ready()){ return 4; } if(keycore::imageRead32(request.data()+4)!=revision_){ return 7; }
		const auto index=request[8]; if(index>=committedCount_ || request[9]){ return 2; }
		for(std::size_t i=10;i<request.size();++i){ if(request[i]){ return 2; } }
		const auto& e=committed_[index]; keycore::imageWrite32(response.data()+4,revision_); response[8]=index; response[9]=0; keycore::imageWrite32(response.data()+10,e.info.id);
		response[14]=(e.info.kind==keycore::HistoryEntryKind::Profile?1u:0u)|(e.info.active?2u:0u)|(e.info.protectedEntry?4u:0u)|(e.info.recoveryRequired?8u:0u); response[15]=e.nameLength; return 0;
	}
	std::uint8_t entryName(const keycore::ConfigPacket& request,keycore::ConfigPacket& response) const{
		if(!ready()){ return 4; } if(keycore::imageRead32(request.data()+4)!=revision_){ return 7; }
		const auto index=request[8],part=request[9]; if(index>=committedCount_ || part>=4){ return 2; }
		for(std::size_t i=10;i<request.size();++i){ if(request[i]){ return 2; } }
		keycore::imageWrite32(response.data()+4,revision_); std::copy_n(committed_[index].name.data()+part*8,8,response.data()+8); return 0;
	}
	// 暗号化バックアップ内部用KCE v2。公開経路はManagerHistoryBackupSourceの認証境界に限定する。
	template<class Guard> bool readCommittedHistoryEntry(keycore::HistoryResizeContext c,std::uint32_t id,CommittedEntry& out,Guard guard){
		out.fill(0);
		if(!id || !validContext(c) || proposal_ || !guard()){ return false; }
		View view{}; if(service_.read(current_,scratch_,view,guard)!=Source::CompactV2 || view.revision!=revision_){ return false; }
		if(Backup::encode(codec_,BoardId,geometry(),view,id,scratch_,out) && guard()){ return true; }
		out.fill(0); return false;
	}
	// 全履歴の事前確認は既存の確定画像領域を再利用し、呼出し元の画像を変更しない。
	template<class Guard> bool matchesCommittedHistory(keycore::HistoryResizeContext c,const HistoryPayload& backup,Guard guard){
		if(!validContext(c) || proposal_ || &backup==&current_ || &backup==&candidate_ || !guard()){ return false; }
		View view{}; if(service_.read(current_,scratch_,view,guard)!=Source::CompactV2 || view.revision!=revision_){ return false; }
		return current_==backup && guard();
	}
	// 確定履歴だけをKCHI v2として返す。全画像の追加バッファは確保しない。
	template<class Guard> bool readCommittedHistoryImage(keycore::HistoryResizeContext c,std::uint32_t id,std::uint8_t* out,std::size_t capacity,std::size_t& written,Guard guard){
		written=0;
		if(!out || capacity<CompleteImage::ImageBytes){ return false; }
		std::fill_n(out,CompleteImage::ImageBytes,0);
		if(!id || !validContext(c) || proposal_ || !guard()){ return false; }
		View view{}; if(service_.read(current_,scratch_,view,guard)!=Source::CompactV2 || view.revision!=revision_){ return false; }
		for(std::size_t i=0;i<view.count;++i){
			const auto& e=view.entries[i]; if(e.info.id!=id){ continue; }
			if(CompleteImage::encodeTo(codec_,BoardId,e,scratch_,out,capacity) && guard()){ written=CompleteImage::ImageBytes; return true; }
			std::fill_n(out,CompleteImage::ImageBytes,0); return false;
		}
		return false;
	}
	// 完全性確認済みバックアップだけを信頼済み内部処理から受け取る。通信・再認証は外側で拘束する。
	template<class Bytes,class Guard> ImportStatus prepareHistoryImport(keycore::HistoryResizeContext c,const Bytes& in,std::uint32_t target,ImportPreview& preview,std::uint64_t& id,Guard guard){
		return prepareImport(c,preview,id,guard,[&](){ return Import::single(codec_,current_,in,target,BoardId,revision_,geometry(),scratch_,candidate_); });
	}
	template<class Guard> ImportStatus prepareHistoryImportWhole(keycore::HistoryResizeContext c,const HistoryPayload& in,ImportPreview& preview,std::uint64_t& id,Guard guard){
		return prepareImport(c,preview,id,guard,[&](){ return Import::whole(codec_,current_,in,BoardId,revision_,geometry(),scratch_,candidate_); });
	}
	template<class Guard> Result confirmHistoryImport(keycore::HistoryResizeContext c,std::uint64_t id,bool confirmed,Guard guard){
		if(!importing_){ return Result::Conflict; }
		const bool accepted=confirmed && id && id==proposal_ && same(context_,c) && validContext(c) && guard();
		if(!accepted){ clearProposal(); return Result::Conflict; }
		importing_=false; clearProposal();
		View v{}; if(!codec_.decode(BoardId,geometry(),current_,scratch_,v)){ wipeCandidate(); return Result::Invalid; }
		const auto* e=active(v); if(!e || !runtime_.matches(*e,compare_,reserved_) || !capture() || !guard()){ wipeCandidate(); return Result::Conflict; }
		importWriting_=true;
		const auto r=prepared(service_.beginPreparedImport(current_,candidate_,scratch_,true,[&](){ return guard() && unchanged(); }),false,true);
		historyOperation_=r==R::Pending; return stagedResult(r);
	}
	// 準備時の確定画像を既存候補領域に保持し、別の全画像領域を追加しない。
	template<class Guard> bool prepareHistoryEdit(keycore::HistoryResizeContext c,const keycore::HistoryEditRequest& request,keycore::HistoryEditStatus& status,std::uint64_t& id,Guard guard){
		using E=keycore::HistoryEditStatus; status=E::Invalid; id=0; clearProposal();
		if(formatEdit(request)){
			if(!checkFormatBase(c,request,guard) || !reserveProposal(c)){ return false; }
			edit_=request; id=proposal_; status=E::Ready; return true;
		}
		if(!validContext(c) || !cleanCommitted(guard)){ return false; }
		status=keycore::HistoryCompactEdit<Codec>::build(codec_,current_,BoardId,revision_,geometry(),request,scratch_,candidate_);
		if(!guard()){ status=E::Invalid; return false; }
		if(status==E::Ready){ if(!reserveProposal(c)){ status=E::Invalid; return false; } edit_=request; id=proposal_; }
		return true;
	}
	template<class Guard> bool prepareHistoryResize(keycore::HistoryResizeContext c,keycore::HistoryLimits requested,const std::uint32_t* selected,std::size_t count,HistoryView& view,Guard guard){
		using S=keycore::HistorySnapshotResizeStatus; view={}; clearProposal();
		if(count>selected_.size() || (count && !selected) || !validContext(c) || !cleanCommitted(guard)){ return false; }
		View current{}; if(!codec_.decode(BoardId,geometry(),current_,scratch_,current)){ return false; }
		view.revision=revision_; view.limits=current.limits; view.requested=requested; view.count=current.count;
		std::array<keycore::HistoryResizeEntry,10> info{};
		for(std::size_t i=0;i<current.count;++i){ const auto& e=current.entries[i]; info[i]=e.info; view.entries[i]={e.info,e.nameLength,e.name}; }
		auto& cap=view.capacity; cap.plan=keycore::planHistoryResize(geometry(),current.limits,requested,info.data(),current.count,selected,count); cap.reservedBytes=cap.fixedBytes=40960; cap.maxEntries=10;
		cap.fixedLimitExceeded=!requested.profiles || requested.profiles>10 || requested.history>10-requested.profiles;
		cap.deltaKnown=cap.plan.current.requiredBytes && cap.plan.requested.requiredBytes;
		if(cap.deltaKnown){ cap.minimumDeltaBytes=static_cast<std::int64_t>(cap.plan.requested.requiredBytes)-cap.plan.current.requiredBytes; }
		std::size_t used=0; view.status=keycore::HistoryCompactEdit<Codec>::resize(codec_,current_,BoardId,revision_,geometry(),requested,selected,count,scratch_,candidate_,used);
		if(!guard()){ view={}; return false; }
		if(view.status==S::Ready){ if(!reserveProposal(c)){ view={}; return false; } resizing_=true; requested_=requested; selectedCount_=count; if(count){ std::copy_n(selected,count,selected_.begin()); } view.status=S::AwaitingConfirmation; view.proposal=proposal_; }
		return true;
	}
	template<class Guard> Result confirmHistoryEdit(keycore::HistoryResizeContext c,const keycore::HistoryEditRequest& request,std::uint64_t id,bool confirmed,Guard guard){
		const bool accepted=confirmed && id && id==proposal_ && !expanded_ && !resizing_ && !importing_ && same(context_,c) && same(edit_,request) && (formatEdit(request)?(checkFormatBase(c,request,guard) && current_==candidate_):checkProposal(c,guard)); clearProposal();
		if(!accepted){ return Result::Conflict; }
		auto r=R::Invalid;
		if(request.kind==keycore::HistoryEditKind::MigrateFormat){ r=beginMigration(revision_,true,guard); }
		else if(request.kind==keycore::HistoryEditKind::DowngradeFormat){ r=beginDowngrade(revision_,true,guard); }
		else{ r=beginEdit(revision_,request,true,guard); }
		historyOperation_=r==R::Pending; return stagedResult(r);
	}
	template<class Guard> Result confirmHistoryResize(keycore::HistoryResizeContext c,keycore::HistoryLimits requested,const std::uint32_t* selected,std::size_t count,std::uint64_t id,bool confirmed,Guard guard){
		const bool accepted=confirmed && id && id==proposal_ && resizing_ && same(context_,c) && requested.history==requested_.history && requested.profiles==requested_.profiles && count==selectedCount_ && (!count || (selected && std::equal(selected_.begin(),selected_.begin()+count,selected))) && checkProposal(c,guard); clearProposal();
		if(!accepted){ return Result::Conflict; }
		const auto r=beginResize(revision_,requested,selected,count,true,guard); historyOperation_=r==R::Pending; return stagedResult(r);
	}
	void cancelHistory(){ clearProposal(); if(historyOperation_){ abort(); historyOperation_=false; } }
	template<class Guard,class Current> Result advanceHistory(Guard guard,Current current){
		if(!historyOperation_){ return Result::Idle; } const auto r=advance(guard,current); if(r!=R::Pending){ historyOperation_=false; } return stagedResult(r);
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
