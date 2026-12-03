#pragma once
#include <keycore/manager_http_peer.hpp>
#include <keycore/manager_write_coordinator.hpp>
#include <history_snapshot_resize.hpp>
#include <keymap_store.hpp>
namespace keycore {
// 検証済みManager接続専用。履歴操作の候補と承認対象を固定し、外側タスクでだけ保存を進める。
// Storeは同じ通常保存サービスを共有する。clockとguardは信頼済みの単一実行文脈から供給する。
template<class Store> class ManagerHistoryWrite {
	using R=StagedStoreResult;
	Store& store_;
	ManagerAccess& access_;
	ManagerWriteCoordinator& coordinator_;
	const std::uint64_t device_;
	ManagerWriteTarget target_{};
	ManagerTransport transport_=ManagerTransport::Http;
	HistoryResizeContext context_{};
	HistoryEditRequest edit_{};
	HistoryLimits limits_{};
	std::array<std::uint32_t,Store::HistoryView::MaxEntries> selected_{};
	std::size_t count_=0;
	std::uint64_t proposal_=0,ticket_=0;
	bool resizing_=false;
	bool peerAllowed(const ManagerHttpPeer& peer) const{
		return device_ && peer.usbManagement && peer.channel && peer.generation && coordinator_.usesAccess(access_) && (peer.transport==ManagerTransport::Http || peer.transport==ManagerTransport::VerifiedHttps) && access_.admit(ManagerOperation::ReadKeymap,{peer.transport,false,false,false,false,peer.generation});
	}
	bool samePeer(const ManagerHttpPeer& peer,std::uint64_t target) const{
		return target && target==target_.target && target_.channel==peer.channel && target_.generation==peer.generation && transport_==peer.transport && peerAllowed(peer);
	}
	void clear(){ target_={}; context_={}; edit_={}; limits_={}; count_=0; proposal_=0; ticket_=0; resizing_=false; }
	void release(){
		if(ticket_){ coordinator_.finishWrite(ticket_); }
		else if(target_.target){ coordinator_.cancelReservation(target_); }
		clear();
	}
	template<class Clock> bool reserve(const ManagerHttpPeer& peer,std::uint32_t revision,Clock clock){
		poll(clock());
		if(target_.target || store_.stagedPending() || !revision || !peerAllowed(peer) || !coordinator_.reserveNew(ManagerWriteKind::Save,peer.channel,peer.transport,clock(),target_)){ return false; }
		transport_=peer.transport; context_={device_,target_.target,revision}; return true;
	}
public:
	using View=typename Store::HistoryView;
	ManagerHistoryWrite(Store& store,ManagerAccess& access,ManagerWriteCoordinator& coordinator,std::uint64_t device):store_(store),access_(access),coordinator_(coordinator),device_(device){}
	ManagerHistoryWrite(const ManagerHistoryWrite&)=delete;
	ManagerHistoryWrite& operator=(const ManagerHistoryWrite&)=delete;
	bool pending() const{ return target_.target!=0; }
	bool writing() const{ return ticket_!=0; }
	// 予約取消はこの操作だけに限定し、通常保存の途中状態には触れない。
	void cancel(){ if(!pending()){ return; } store_.cancelHistory(); release(); }
	void poll(std::uint32_t now){ if(pending() && !writing() && !coordinator_.reservationValid(target_,now)){ cancel(); } }
	void channelClosed(std::uint64_t channel){ if(channel && target_.channel==channel){ cancel(); } coordinator_.channelClosed(channel); }
	template<class Clock,class Guard> bool prepareEdit(const ManagerHttpPeer& peer,std::uint32_t revision,const HistoryEditRequest& request,HistoryEditStatus& status,std::uint64_t& target,Clock clock,Guard guard){
		status=HistoryEditStatus::Invalid; target=0;
		if(!reserve(peer,revision,clock)){ return false; }
		edit_=request;
		const bool ok=store_.prepareHistoryEdit(context_,edit_,status,proposal_,[&](){ return guard() && coordinator_.reservationValid(target_,clock()); });
		if(!ok || status!=HistoryEditStatus::Ready || !proposal_){ cancel(); return ok; }
		target=target_.target; return true;
	}
	template<class Clock,class Guard> bool prepareResize(const ManagerHttpPeer& peer,std::uint32_t revision,HistoryLimits requested,const std::uint32_t* selected,std::size_t count,View& view,std::uint64_t& target,Clock clock,Guard guard){
		view={}; target=0;
		if(count>selected_.size() || (count && !selected) || !reserve(peer,revision,clock)){ return false; }
		resizing_=true; limits_=requested; count_=count; if(count){ std::copy_n(selected,count,selected_.begin()); }
		const bool ok=store_.prepareHistoryResize(context_,limits_,selected_.data(),count_,view,[&](){ return guard() && coordinator_.reservationValid(target_,clock()); });
		proposal_=view.proposal; view.proposal=0;
		if(!ok || view.status!=HistorySnapshotResizeStatus::AwaitingConfirmation || !proposal_){ cancel(); return ok; }
		target=target_.target; return true;
	}
	std::uint32_t beginReauth(const ManagerHttpPeer& peer,std::uint64_t target,std::uint32_t now){
		poll(now); if(writing() || !samePeer(peer,target)){ return 0; } return coordinator_.beginReauth(target_,now);
	}
	// 操作番号は確認にだけ使用し、編集内容を再受信しない。
	template<class Clock,class Guard> R confirm(const ManagerHttpPeer& peer,std::uint64_t target,bool confirmed,Clock clock,Guard guard){
		poll(clock());
		if(writing()){ return R::Busy; }
		if(!samePeer(peer,target)){ return R::Denied; }
		if(!confirmed || !guard()){ cancel(); return R::Denied; }
		ticket_=coordinator_.beginWrite(target_,transport_,clock());
		if(!ticket_){ cancel(); return R::Denied; }
		auto allowed=[&](){ return guard() && coordinator_.canContinue(ticket_,clock()); };
		auto result=R::Invalid;
		if(resizing_){ result=store_.confirmHistoryResize(context_,limits_,selected_.data(),count_,proposal_,true,allowed); }
		else{ result=store_.confirmHistoryEdit(context_,edit_,proposal_,true,allowed); }
		if(result!=R::Pending){ store_.cancelHistory(); release(); }
		return result;
	}
	bool cancel(const ManagerHttpPeer& peer,std::uint64_t target){ if(writing() || !samePeer(peer,target)){ return false; } cancel(); return true; }
	// USB応答完了・認証器待機・実走査・物理許可はguardで毎回検査する。
	template<class Clock,class Guard,class Current> R advance(Clock clock,Guard guard,Current current){
		if(!writing()){ return R::Idle; }
		const auto result=store_.advanceHistory([&](){ return guard() && coordinator_.canContinue(ticket_,clock()); },current);
		if(result!=R::Pending){ release(); }
		return result;
	}
};
}
