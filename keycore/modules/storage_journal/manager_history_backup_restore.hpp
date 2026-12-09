#pragma once
#include <history_snapshot_import.hpp>
#include <history_resize_confirmation.hpp>
#include <keycore/manager_http_peer.hpp>
#include <keycore/manager_write_coordinator.hpp>
namespace keycore {
// 復号・完全性検証後の内部復元境界。HTTP本文を直接受理せず、事前バックアップの確認は信頼済みguardで行う。
template<class Store> class ManagerHistoryBackupRestore {
	using S=HistoryImportStatus;
	using R=typename Store::Result;
	Store& store_;
	ManagerAccess& access_;
	ManagerWriteCoordinator& coordinator_;
	const std::uint64_t device_;
	ManagerWriteTarget target_{};
	HistoryResizeContext context_{};
	std::uint64_t proposal_=0,ticket_=0;
	bool allowed(const ManagerHttpPeer& p) const{ return device_ && coordinator_.usesAccess(access_) && p.channel && p.usbManagement && p.generation==access_.generation() && p.transport==ManagerTransport::VerifiedHttps && access_.mode()==ManagerMode::Secure; }
	bool same(const ManagerHttpPeer& p,std::uint64_t id) const{ return id && target_.target==id && target_.channel==p.channel && target_.generation==p.generation && allowed(p); }
	bool release(){
		bool ok=true;
		if(ticket_){ ok=coordinator_.finishWrite(ticket_); }else if(target_.target){ coordinator_.cancelReservation(target_); }
		target_={}; context_={}; proposal_=ticket_=0; return ok;
	}
	template<class Clock,class Guard,class Prepare> S prepare(const ManagerHttpPeer& p,std::uint32_t revision,typename Store::ImportPreview& preview,std::uint64_t& id,Clock clock,Guard guard,Prepare build){
		preview={}; id=0; poll(clock());
		if(pending() || !revision || !allowed(p) || !guard() || !coordinator_.reserveNew(ManagerWriteKind::ImportBackup,p.channel,p.transport,clock(),target_)){ return S::Conflict; }
		context_={device_,target_.target,revision};
		const auto result=build([&](){ return guard() && coordinator_.reservationValid(target_,clock()); });
		if(result!=S::Ready || !proposal_ || !guard() || !coordinator_.reservationValid(target_,clock())){ cancel(); preview={}; return result==S::Ready?S::Conflict:result; }
		id=target_.target; return S::Ready;
	}
public:
	using Preview=typename Store::ImportPreview;
	ManagerHistoryBackupRestore(Store& store,ManagerAccess& access,ManagerWriteCoordinator& coordinator,std::uint64_t device):store_(store),access_(access),coordinator_(coordinator),device_(device){}
	ManagerHistoryBackupRestore(const ManagerHistoryBackupRestore&)=delete;
	ManagerHistoryBackupRestore& operator=(const ManagerHistoryBackupRestore&)=delete;
	std::uint64_t deviceId() const{ return device_; }
	bool pending() const{ return target_.target!=0; }
	bool writing() const{ return ticket_!=0; }
	void cancel(){ if(pending()){ store_.cancelHistory(); release(); } }
	void poll(std::uint32_t now){ if(pending() && !writing() && !coordinator_.reservationValid(target_,now)){ cancel(); } }
	void channelClosed(std::uint64_t channel){ if(channel && target_.channel==channel){ cancel(); } coordinator_.channelClosed(channel); }
	template<class Bytes,class Clock,class Guard> S prepareSingle(const ManagerHttpPeer& p,std::uint32_t revision,const Bytes& in,std::uint32_t destination,Preview& preview,std::uint64_t& id,Clock clock,Guard guard){
		return prepare(p,revision,preview,id,clock,guard,[&](auto permit){ return store_.prepareHistoryImport(context_,in,destination,preview,proposal_,permit); });
	}
	template<class Clock,class Guard> S prepareWhole(const ManagerHttpPeer& p,std::uint32_t revision,const typename Store::HistoryPayload& in,Preview& preview,std::uint64_t& id,Clock clock,Guard guard){
		return prepare(p,revision,preview,id,clock,guard,[&](auto permit){ return store_.prepareHistoryImportWhole(context_,in,preview,proposal_,permit); });
	}
	std::uint32_t beginReauth(const ManagerHttpPeer& p,std::uint64_t id,std::uint32_t now){ poll(now); if(writing() || !same(p,id)){ return 0; } return coordinator_.beginReauth(target_,now); }
	// 予約番号のみで確定し、再認証・新規物理承認・内容確認を全て要求する。物理書込みは後続advanceに限定する。
	template<class Clock,class Guard> R confirm(const ManagerHttpPeer& p,std::uint64_t id,bool confirmed,Clock clock,Guard guard){
		poll(clock()); if(writing()){ return R::Busy; } if(!same(p,id)){ return R::Denied; }
		if(!confirmed || !guard()){ cancel(); return R::Denied; }
		ticket_=coordinator_.beginWrite(target_,p.transport,clock()); if(!ticket_){ cancel(); return R::Denied; }
		const auto r=store_.confirmHistoryImport(context_,proposal_,true,[&](){ return guard() && coordinator_.canContinue(ticket_,clock()); });
		if(r!=R::Pending){ cancel(); } return r;
	}
	// 配送完了・接続・認証器待機をguardで確認する。現用画像を変更しないためRAM切替を許可しない。
	template<class Clock,class Guard> R advance(Clock clock,Guard guard){
		if(!writing()){ return R::Idle; }
		struct NoApply { std::uint32_t now=0; bool allowed=false,remoteReleased=false; };
		const auto r=store_.advanceHistory([&](){ return guard() && coordinator_.canContinue(ticket_,clock()); },[](){ return NoApply{}; });
		if(r!=R::Pending && !release()){ return r==R::Saved?R::CommitUncertain:R::StorageError; }
		return r;
	}
};
}
