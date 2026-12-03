#pragma once
#include "history_runtime.hpp"
#include <history_reserved_service.hpp>
#include <keymap_store.hpp>
#include <dance_save_target.hpp>
namespace ss44 {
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
	bool booted_=false;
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
	auto converter(){ return [this](std::uint32_t board,const typename Codec::Legacy& old,typename Codec::Image& out){ return codec_.fromLegacy(board,old,out); }; }
public:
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
	bool stagedPending() const{ return service_.pending(); }
	Result stagedState() const{ return state_; }
	void abortStagedSave(){ if(stagedPending()){ service_.cancel(); state_=Result::Aborted; } }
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
		if(!ready() || &map!=&map_ || !allowed){ return finish(R::Denied); }
		if(!idle){ return Result::Busy; }
		if(!guard()){ return finish(R::Denied); }
		if(!capture()){ return finish(R::Invalid); }
		const auto result=service_.beginActiveSave(scratch_,legacy_,candidate_,BoardId,{3,3},source_,revision_,codec_,converter(),guard);
		if(result==R::Pending){ nextRevision_=scratch_.revision; }
		return finish(result);
	}
	template<class Guard> Result advanceStagedSave(const keycore::DynamicKeymap& map,Guard guard){
		if(!stagedPending()){ return state_; }
		if(&map!=&map_){ abortStagedSave(); return finish(R::Conflict); }
		return finish(service_.advance(guard));
	}
};
}
