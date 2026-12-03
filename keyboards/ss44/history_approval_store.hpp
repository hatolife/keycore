#pragma once
#include "board.hpp"
#include <history_configuration_image.hpp>
#include <history_reserved_service.hpp>
#include <keymap_store.hpp>
#include <dance_save_target.hpp>
namespace ss44 {
// 48KiB配置に限定したKCKM/KCTD統合保存。単一のサービスに読取り・保存・将来の履歴管理を集約する。
template<class Master,class Port> class HistoryApprovalStore {
	using Codec=keycore::HistoryConfigurationImage<16+4*KeyCount*Layers,32>;
	using Snapshot=keycore::HistorySnapshot<Codec::ImageBytes,10>;
	using Service=keycore::HistoryReservedService<Snapshot,256,4096,Port,16+4*KeyCount*Layers>;
	using Result=keycore::StagedStoreResult;
	using R=keycore::HistoryStoreResult;
	using Source=keycore::HistoryBootSource;
	Master& master_;
	keycore::DynamicKeymap& map_;
	Codec codec_;
	Service service_;
	Snapshot scratch_{};
	typename Codec::Legacy legacy_{};
	typename Codec::Image candidate_{};
	std::array<std::uint8_t,Codec::MaxDanceBytes> dance_{};
	Source source_=Source::Invalid;
	std::uint32_t revision_=0,nextRevision_=0;
	keycore::HistoryLimits limits_{};
	std::uint8_t historyCount_=0,profileCount_=0;
	bool booted_=false;
	Result state_=Result::Idle;
	// 途中候補ではなく、起動時または確定済みの情報だけを表示する。
	void cacheCommitted(){
		limits_=scratch_.limits; historyCount_=profileCount_=0;
		for(std::size_t i=0;i<scratch_.count;++i){
			if(scratch_.entries[i].info.kind==keycore::HistoryEntryKind::History){ ++historyCount_; }else{ ++profileCount_; }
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
	bool capture(){
		const auto n=keycore::danceImageSize(map_,danceCount());
		return n && n<=dance_.size() && keycore::saveKeymap(map_,BoardId,legacy_.data(),legacy_.size()) && exportDanceImage(map_,dance_.data(),n) && codec_.pack(BoardId,legacy_,dance_.data(),n,candidate_);
	}
	auto converter(){ return [this](std::uint32_t board,const typename Codec::Legacy& old,typename Codec::Image& out){ return codec_.fromLegacy(board,old,out); }; }
public:
	HistoryApprovalStore(Master& master,keycore::DynamicKeymap& map,Port& port):master_(master),map_(map),codec_(map),service_(port,{Codec::ImageBytes,64,32,256,4096,40960}){}
	HistoryApprovalStore(const HistoryApprovalStore&)=delete;
	HistoryApprovalStore& operator=(const HistoryApprovalStore&)=delete;
	bool ready() const{ return booted_ && source_!=Source::Invalid && !service_.faulted(); }
	void diagnostic(keycore::ConfigPacket& response) const{
		response[4]=static_cast<std::uint8_t>(source_); response[5]=static_cast<std::uint8_t>(limits_.history); response[6]=static_cast<std::uint8_t>(limits_.profiles);
		response[7]=historyCount_; response[8]=profileCount_; response[9]=ready(); response[10]=10; response[11]=48;
		keycore::imageWrite32(response.data()+12,revision_);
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
			typename Codec::View view;
			const auto& image=scratch_.entries[i].image;
			if(codec_.view(BoardId,image.data(),image.size(),view) && master_.restoreConfigurationAtBoot(map_,view.keymap,view.keymapSize,view.dance,view.danceSize)){ return true; }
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
