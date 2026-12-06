#pragma once
#include "history_runtime.hpp"
#include <history_reserved_service.hpp>
#include <keymap_store.hpp>
#include <dance_save_target.hpp>
namespace ss44 {
struct HistoryApplyEvidence { std::uint32_t now=0; bool allowed=false,remoteReleased=false; };
// 48KiB配置に限定したKCKM/KCTD統合保存。単一のサービスに読取り・保存・将来の履歴管理を集約する。
template<class Master,class Port> class HistoryApprovalStore {
	using Runtime=HistoryRuntimeAdapter<Master>;
	using Codec=typename Runtime::Codec;
	using Snapshot=keycore::HistorySnapshot<Codec::ImageBytes,10>;
	using Service=keycore::HistoryReservedService<Snapshot,256,4096,Port,16+4*KeyCount*Layers>;
	using Result=keycore::StagedStoreResult;
	using R=keycore::HistoryStoreResult;
	using Source=keycore::HistoryBootSource;
	Master& master_;
	keycore::DynamicKeymap& map_;
	Codec codec_;
	Runtime runtime_;
	Service service_;
	Snapshot scratch_{};
	typename Codec::Legacy legacy_{};
	typename Codec::Image candidate_{};
	Source source_=Source::Invalid;
	std::uint32_t revision_=0,nextRevision_=0;
	keycore::HistoryLimits limits_{};
	std::uint8_t historyCount_=0,profileCount_=0;
	std::array<keycore::HistoryManagerEntry,10> committed_{};
	std::size_t committedCount_=0;
	bool booted_=false,historyPending_=false;
	bool queued_=false,prepared_=false,ownedHistory_=false,resize_=false;
	keycore::HistoryResizeContext commandContext_{};
	keycore::HistoryEditRequest commandEdit_{};
	keycore::HistoryLimits commandLimits_{};
	std::array<std::uint32_t,10> commandSelected_{};
	std::size_t commandCount_=0;
	std::uint64_t commandProposal_=0;
	HistoryApplyEvidence (*current_)()=nullptr;
	Result state_=Result::Idle;
	// 途中候補ではなく、起動時または確定済みの情報だけを表示する。
	void cacheCommitted(){
		limits_=scratch_.limits; historyCount_=profileCount_=0; committedCount_=scratch_.count;
		for(std::size_t i=0;i<scratch_.count;++i){
			const auto& e=scratch_.entries[i]; committed_[i]={e.info,e.nameLength,e.name};
			if(e.info.kind==keycore::HistoryEntryKind::History){ ++historyCount_; }else{ ++profileCount_; }
		}
	}
	Result finish(R r){
		switch(r){
		case R::Pending: state_=Result::Pending; break;
		case R::Saved: source_=Source::Current; revision_=nextRevision_; cacheCommitted(); state_=Result::Saved; break;
		case R::Unchanged: state_=Result::Unchanged; break;
		case R::Denied: state_=Result::Denied; break;
		case R::Conflict: state_=Result::Conflict; break;
		case R::Invalid: state_=Result::Invalid; break;
		case R::Aborted: state_=Result::Aborted; break;
		case R::CommitUncertain: source_=Source::Invalid; state_=Result::CommitUncertain; break;
		default: state_=Result::StorageError; break;
		}
		return state_;
	}
	bool capture(){ return runtime_.capture(legacy_,candidate_); }
	const typename Codec::Image* activeImage() const{
		for(std::size_t i=0;i<scratch_.count;++i){ if(scratch_.entries[i].info.active){ return &scratch_.entries[i].image; } }
		return nullptr;
	}
	// 未採用のRAM変更を上書きしない。保存済みの現用画像と現在RAMが一致する場合だけ管理操作を許可する。
	template<class Guard> bool checkHistoryBase(keycore::HistoryResizeContext context,Guard guard){
		if(!ready() || source_!=Source::Current || context.revision!=revision_ || !guard() || !capture()){ return false; }
		typename Service::View view{};
		if(!service_.listCommitted(scratch_,BoardId,context,view,codec_,guard)){ return false; }
		const auto* image=activeImage();
		return image && *image==candidate_ && runtime_.matchesCaptured(candidate_) && guard();
	}
	Result startHistory(R result){
		if(result==R::Pending){ nextRevision_=scratch_.revision; historyPending_=true; }
		return finish(result);
	}
	// 候補の全バイトは予約時に固定し、物理承認後の外側タスクでのみ生成・確認する。
	void clearCommand(){ queued_=prepared_=ownedHistory_=resize_=false; commandContext_={}; commandEdit_={}; commandLimits_={}; commandSelected_={}; commandCount_=0; commandProposal_=0; }
	template<class Guard> Result prepareCommand(Guard guard){
		queued_=false;
		if(resize_){
			HistoryView view{};
			if(!prepareHistoryResize(commandContext_,commandLimits_,commandSelected_.data(),commandCount_,view,guard)){ clearCommand(); return finish(R::Denied); }
			if(view.status==keycore::HistorySnapshotResizeStatus::Unchanged){ clearCommand(); return finish(R::Unchanged); }
			commandProposal_=view.proposal;
			if(view.status!=keycore::HistorySnapshotResizeStatus::AwaitingConfirmation || !commandProposal_){ cancelHistory(); clearCommand(); return finish(R::Conflict); }
		}else{
			keycore::HistoryEditStatus status;
			if(!prepareHistoryEdit(commandContext_,commandEdit_,status,commandProposal_,guard)){ clearCommand(); return finish(R::Denied); }
			if(status==keycore::HistoryEditStatus::Unchanged){ clearCommand(); return finish(R::Unchanged); }
			if(status!=keycore::HistoryEditStatus::Ready || !commandProposal_){ cancelHistory(); clearCommand(); return finish(R::Conflict); }
		}
		prepared_=ownedHistory_=true; return finish(R::Pending);
	}
	template<class Guard> Result advanceCommand(Guard guard){
		if(prepared_){
			prepared_=false;
			const auto result=resize_?confirmHistoryResize(commandContext_,commandLimits_,commandSelected_.data(),commandCount_,commandProposal_,true,guard):confirmHistoryEdit(commandContext_,commandEdit_,commandProposal_,true,guard);
			if(result!=Result::Pending){ cancelHistory(); clearCommand(); }
			return result;
		}
		const auto result=advanceHistory(guard,current_);
		if(result!=Result::Pending){ clearCommand(); }
		return result;
	}
	auto converter(){ return [this](std::uint32_t board,const typename Codec::Legacy& old,typename Codec::Image& out){ return codec_.fromLegacy(board,old,out); }; }
public:
	using HistoryView=typename Service::View;
	using SaveImage=typename Codec::Image;
	// 信頼済みManagerの予約用。HIDの未実行操作を通常保存として消費しない。
	bool captureManagerSave(SaveImage& image){
		image[0]=0;
		return ready() && !queued_ && !ownedHistory_ && !historyPending_ && !stagedPending() && runtime_.capture(legacy_,image);
	}
	// 予約時に内部でcaptureした画像だけを比較する。Flash保存中もRAM差替えを拒否する。
	bool matchesManagerSave(const SaveImage& image) const{ return ready() && !queued_ && !ownedHistory_ && !historyPending_ && runtime_.matchesCaptured(image); }
	template<class Guard> Result beginManagerSave(const SaveImage& image,Guard guard){
		if(stagedPending()){ return Result::Busy; }
		if(!matchesManagerSave(image)){ return Result::Conflict; }
		return beginStagedSave(map_,true,true,[&](){ return guard() && matchesManagerSave(image); });
	}
	template<class Guard> Result advanceManagerSave(const SaveImage& image,Guard guard){ return advanceStagedSave(map_,[&](){ return guard() && matchesManagerSave(image); }); }
	using CommittedPayload=typename Service::Payload;
	// 外側の認証済み読取り処理専用。HIDやHTTPへ直接公開しない。
	template<class ReadGuard> bool readCommittedHistory(keycore::HistoryResizeContext context,CommittedPayload& out,ReadGuard guard){
		if(!ready() || source_!=Source::Current || context.revision!=revision_ || queued_ || stagedPending() || historyPending_){ out.fill(0); return false; }
		return service_.readCommitted(scratch_,out,BoardId,context,codec_,guard);
	}
	using CommittedEntry=typename keycore::HistoryBackupEntry<Snapshot>::Bytes;
	// 外側の認証済み読取り処理専用。全履歴の出力バッファを追加しない。
	template<class ReadGuard> bool readCommittedHistoryEntry(keycore::HistoryResizeContext context,std::uint32_t id,CommittedEntry& out,ReadGuard guard){
		if(!ready() || source_!=Source::Current || context.revision!=revision_ || queued_ || stagedPending() || historyPending_){ out.fill(0); return false; }
		return service_.readCommittedEntry(scratch_,out,BoardId,context,id,codec_,guard);
	}
	// RAM試験適用の候補として確定KCHIだけを借用出力へコピーする。Flashは変更しない。
	template<class ReadGuard> bool readCommittedHistoryImage(keycore::HistoryResizeContext context,std::uint32_t id,std::uint8_t* out,std::size_t capacity,std::size_t& written,ReadGuard guard){
		written=0;
		if(!out || capacity<Codec::ImageBytes){ return false; }
		std::fill_n(out,Codec::ImageBytes,0);
		if(!ready() || source_!=Source::Current || context.revision!=revision_ || queued_ || stagedPending() || historyPending_){ return false; }
		if(!service_.readCommittedImage(scratch_,out,capacity,BoardId,context,id,codec_,guard)){ return false; }
		written=Codec::ImageBytes; return true;
	}
	HistoryApprovalStore(Master& master,keycore::DynamicKeymap& map,Port& port):master_(master),map_(map),codec_(map),runtime_(master,map),service_(port,{Codec::ImageBytes,64,32,256,4096,40960}){}
	HistoryApprovalStore(const HistoryApprovalStore&)=delete;
	HistoryApprovalStore& operator=(const HistoryApprovalStore&)=delete;
	bool ready() const{ return booted_ && source_!=Source::Invalid && !service_.faulted(); }
	void diagnostic(keycore::ConfigPacket& response) const{
		response[4]=static_cast<std::uint8_t>(source_); response[5]=static_cast<std::uint8_t>(limits_.history); response[6]=static_cast<std::uint8_t>(limits_.profiles);
		response[7]=historyCount_; response[8]=profileCount_; response[9]=ready(); response[10]=10; response[11]=48;
		keycore::imageWrite32(response.data()+12,revision_);
	}
	// 確定済みのメタデータのみ返す。候補・生画像・認証情報は公開しない。
	std::uint8_t entryDiagnostic(const keycore::ConfigPacket& request,keycore::ConfigPacket& response) const{
		if(!ready()){ return 4; }
		if(keycore::imageRead32(request.data()+4)!=revision_){ return 7; }
		const auto index=request[8],part=request[9];
		for(std::size_t i=10;i<request.size();++i){ if(request[i]){ return 2; } }
		if(index>=committedCount_ || part){ return 2; }
		const auto& e=committed_[index];
		keycore::imageWrite32(response.data()+4,revision_); response[8]=index; response[9]=part;
		keycore::imageWrite32(response.data()+10,e.info.id);
		response[14]=(e.info.kind==keycore::HistoryEntryKind::Profile?1u:0u)|(e.info.active?2u:0u)|(e.info.protectedEntry?4u:0u)|(e.info.recoveryRequired?8u:0u);
		response[15]=e.nameLength;
		return 0;
	}
	std::uint8_t entryName(const keycore::ConfigPacket& request,keycore::ConfigPacket& response) const{
		if(!ready()){ return 4; }
		if(keycore::imageRead32(request.data()+4)!=revision_){ return 7; }
		const auto index=request[8],part=request[9];
		for(std::size_t i=10;i<request.size();++i){ if(request[i]){ return 2; } }
		if(index>=committedCount_ || part>=4){ return 2; }
		keycore::imageWrite32(response.data()+4,revision_);
		std::copy_n(committed_[index].name.data()+part*8,8,response.data()+8); return 0;
	}
	bool stagedPending() const{ return prepared_ || service_.pending(); }
	Result stagedState() const{ return state_; }
	void abortStagedSave(){
		if(ownedHistory_){ prepared_=false; cancelHistory(); clearCommand(); state_=Result::Aborted; }
		else if(stagedPending() && !historyPending_){ service_.cancel(); state_=Result::Aborted; }
		else if(queued_){ clearCommand(); }
	}
	// op9の新規予約からのみ呼ぶ。空要求は以前の未実行候補を消去する。
	bool queueHistoryCommand(const std::uint8_t* data,std::size_t size,std::uint32_t session,HistoryApplyEvidence (*current)()){
		if(stagedPending() || historyPending_){ return false; }
		clearCommand();
		if(!data && !size){ return true; }
		if(!data || size!=48 || !session || !current || !ready() || source_!=Source::Current || keycore::imageRead32(data)!=revision_){ return false; }
		const auto kind=data[4];
		if(kind==6){
			const auto count=data[7];
			if(data[5]>10 || !data[6] || data[6]>10 || data[5]+data[6]>10 || count>10){ return false; }
			commandLimits_={data[5],data[6]}; commandCount_=count;
			for(std::size_t i=0;i<10;++i){ const auto id=keycore::imageRead32(data+8+i*4); if((i<count)!=bool(id)){ return false; } commandSelected_[i]=id; }
			resize_=true;
		}else{
			if(kind>5 || data[5]>32 || data[6]>1 || data[7]){ return false; }
			commandEdit_.kind=static_cast<keycore::HistoryEditKind>(kind); commandEdit_.nameLength=data[5]; commandEdit_.protection=data[6]!=0; commandEdit_.id=keycore::imageRead32(data+8); commandEdit_.evict=keycore::imageRead32(data+12); std::copy_n(data+16,32,commandEdit_.name.begin());
			if(!commandEdit_.id || !keycore::history_edit_detail::validName(commandEdit_) || (kind!=0 && kind!=2 && commandEdit_.nameLength) || (kind!=1 && commandEdit_.protection) || (kind!=4 && commandEdit_.evict)){ return false; }
		}
		commandContext_={BoardId,session,revision_}; current_=current; queued_=true; return true;
	}
	std::size_t danceCount() const{ return master_.danceCount(); }
	bool exportDanceImage(const keycore::DynamicKeymap& map,std::uint8_t* out,std::size_t size) const{ return master_.exportDanceImage(map,out,size); }
	bool matchesDanceImage(const keycore::DynamicKeymap& map,const std::uint8_t* in,std::size_t size) const{ return master_.matchesDanceImage(map,in,size); }
	// 起動時の読取り専用区間から一度だけ呼ぶ。旧領域の復元も新領域にコミット痕跡がない場合に限定する。
	bool restoreAtBoot(){
		if(booted_){ return false; }
		booted_=true;
		source_=service_.bootProbe(scratch_,legacy_,BoardId,{3,3},codec_,converter());
		revision_=scratch_.revision;
		if(source_!=Source::Invalid){ cacheCommitted(); }
		if(source_==Source::Empty){ return true; }
		if(source_==Source::Invalid){ return false; }
		for(std::size_t i=0;i<scratch_.count;++i){
			if(!scratch_.entries[i].info.active){ continue; }
			if(runtime_.restoreAtBoot(scratch_.entries[i].image)){ return true; }
			break;
		}
		source_=Source::Invalid; return false;
	}
	template<class Guard> Result beginStagedSave(const keycore::DynamicKeymap& map,bool allowed,bool idle,Guard guard){
		if(stagedPending()){ return Result::Busy; }
		if(state_==Result::CommitUncertain){ return state_; }
		if(!ready() || &map!=&map_ || !allowed){ return finish(R::Denied); }
		if(!idle){ return Result::Busy; }
		if(!guard()){ return finish(R::Denied); }
		if(queued_){ return prepareCommand(guard); }
		if(!capture()){ return finish(R::Invalid); }
		const auto result=service_.beginActiveSave(scratch_,legacy_,candidate_,BoardId,{3,3},source_,revision_,codec_,converter(),guard);
		if(result==R::Pending){ nextRevision_=scratch_.revision; }
		return finish(result);
	}
	template<class Guard> Result advanceStagedSave(const keycore::DynamicKeymap& map,Guard guard){
		if(ownedHistory_){ if(&map!=&map_){ abortStagedSave(); return finish(R::Conflict); } return advanceCommand(guard); }
		if(historyPending_){ return Result::Busy; }
		if(!stagedPending()){ return state_; }
		if(&map!=&map_){ abortStagedSave(); return finish(R::Conflict); }
		return finish(service_.advance(guard));
	}
	// 信頼済み外側タスク専用。上位の共有Coordinatorで通常保存・FIDO・他設定取引を予約前から排他する。
	// 共有作業領域を再利用し、外部の全画像バッファを要求しない。旧形式/空状態では通常明示保存を先に行う。
	bool historyPending() const{ return historyPending_; }
	void cancelHistory(){
		if(stagedPending() && !historyPending_){ return; }
		service_.cancel();
		if(historyPending_){ historyPending_=false; state_=Result::Aborted; }
	}
	template<class ReadGuard> bool prepareHistoryEdit(keycore::HistoryResizeContext context,const keycore::HistoryEditRequest& request,keycore::HistoryEditStatus& status,std::uint64_t& proposal,ReadGuard guard){
		status=keycore::HistoryEditStatus::Invalid; proposal=0;
		if(stagedPending()){ return false; }
		if(!checkHistoryBase(context,guard)){ cancelHistory(); return false; }
		return service_.prepareEditCompact(scratch_,BoardId,context,request,status,proposal,codec_,guard);
	}
	template<class ReadGuard> bool prepareHistoryResize(keycore::HistoryResizeContext context,keycore::HistoryLimits requested,const std::uint32_t* selected,std::size_t selectedCount,HistoryView& view,ReadGuard guard){
		view={};
		if(stagedPending()){ return false; }
		if(!checkHistoryBase(context,guard)){ cancelHistory(); return false; }
		return service_.prepareCompact(scratch_,BoardId,context,requested,selected,selectedCount,view,codec_,guard);
	}
	template<class Guard> Result confirmHistoryEdit(keycore::HistoryResizeContext context,const keycore::HistoryEditRequest& request,std::uint64_t proposal,bool confirmed,Guard guard){
		if(stagedPending()){ return Result::Busy; }
		if(state_==Result::CommitUncertain){ return state_; }
		if(!confirmed || !checkHistoryBase(context,guard)){ cancelHistory(); return finish(R::Denied); }
		return startHistory(service_.confirmEditCompact(scratch_,BoardId,context,request,proposal,true,codec_,[&](){ return guard() && runtime_.matchesCaptured(candidate_); }));
	}
	template<class Guard> Result confirmHistoryResize(keycore::HistoryResizeContext context,keycore::HistoryLimits requested,const std::uint32_t* selected,std::size_t selectedCount,std::uint64_t proposal,bool confirmed,Guard guard){
		if(stagedPending()){ return Result::Busy; }
		if(state_==Result::CommitUncertain){ return state_; }
		if(!confirmed || !checkHistoryBase(context,guard)){ cancelHistory(); return finish(R::Denied); }
		return startHistory(service_.confirmCompact(scratch_,BoardId,context,requested,selected,selectedCount,proposal,true,codec_,[&](){ return guard() && runtime_.matchesCaptured(candidate_); }));
	}
	// guardは各物理操作と確定後も最新の権限を検査する。currentは確定後の新しい入力・USB証拠を返す。
	// RAM反映に失敗した場合はFlash確定を取り消さず、再起動復元まで追加保存を拒否する。
	template<class Guard,class Current> Result advanceHistory(Guard guard,Current current){
		if(!historyPending_){ if(stagedPending()){ return Result::Busy; } return state_; }
		const auto r=service_.advance([&](){ return guard() && runtime_.matchesCaptured(candidate_); });
		if(r==R::Pending){ return state_; }
		historyPending_=false;
		if(r==R::Saved){
			const auto* image=activeImage();
			if(!image || !runtime_.matchesCaptured(candidate_)){ return finish(R::CommitUncertain); }
			if(*image!=candidate_){
				const HistoryApplyEvidence e=current();
				if(!e.allowed || !guard() || !runtime_.matchesCaptured(candidate_) || !runtime_.apply(*image,e.now,e.allowed,e.remoteReleased) || !runtime_.matchesCaptured(*image)){ return finish(R::CommitUncertain); }
			}
		}
		return finish(r);
	}
};
}
