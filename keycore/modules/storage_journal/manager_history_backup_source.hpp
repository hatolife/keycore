#pragma once
#include <history_resize_confirmation.hpp>
#include <keycore/manager_http_peer.hpp>
#include <keycore/manager_write_coordinator.hpp>
namespace keycore {
// 暗号化処理への内部接続。HTTPルートを登録せず、平文のKCEを外部へ返さない。
// ExportHistoryBackupの再認証対象はこの単一サービスが発行する。ClockとSinkは信頼済み内部処理とする。
// Sinkは借用中に暗号化候補を生成し、withEntryが成功した場合に限り候補を公開する。
template<class Store> class ManagerHistoryBackupSource {
	Store& store_;
	ManagerAccess& access_;
	ManagerOwnerSession& owner_;
	ManagerWriteCoordinator& coordinator_;
	const std::uint64_t device_;
	ManagerHttpPeer peer_{};
	std::uint32_t session_=0,revision_=0,id_=0,started_=0,attempt_=0;
	std::uint64_t serial_=0,target_=0,fido_=0;
	bool busy_=false;
	using Entry=typename Store::CommittedEntry;
	static void wipe(Entry& out){ volatile std::uint8_t* p=out.data(); for(std::size_t i=0;i<out.size();++i){ p[i]=0; } }
	struct Clear { Entry& out; bool& busy; ~Clear(){ wipe(out); busy=false; } };
	bool allowed(const ManagerHttpPeer& p) const{ return device_ && owner_.usesAccess(access_) && coordinator_.usesOwner(access_,owner_) && p.channel && p.usbManagement && p.transport==ManagerTransport::VerifiedHttps && p.generation==access_.generation() && access_.mode()==ManagerMode::Secure; }
	bool same(const ManagerHttpPeer& p) const{ return p.channel==peer_.channel && p.generation==peer_.generation && allowed(p); }
	bool live(std::uint32_t now){ return target_ && same(peer_) && now-started_<30000u && fido_==coordinator_.fidoGeneration() && owner_.sessionId(peer_.channel,now)==session_; }
public:
	ManagerHistoryBackupSource(Store& store,ManagerAccess& access,ManagerOwnerSession& owner,ManagerWriteCoordinator& coordinator,std::uint64_t device):store_(store),access_(access),owner_(owner),coordinator_(coordinator),device_(device){}
	ManagerHistoryBackupSource(const ManagerHistoryBackupSource&)=delete;
	ManagerHistoryBackupSource& operator=(const ManagerHistoryBackupSource&)=delete;
	void cancel(){ if(target_){ owner_.cancelReauth(peer_.channel,ManagerOperation::ExportHistoryBackup,target_); } peer_={}; session_=revision_=id_=started_=attempt_=0; target_=fido_=0; }
	// 対象の改訂とIDを固定し、操作専用の再認証を開始する。結果は認証試行番号であり権限ではない。
private:
	std::uint32_t beginTarget(const ManagerHttpPeer& p,std::uint32_t revision,std::uint32_t id,std::uint32_t now){
		if(busy_ || !allowed(p) || !revision || serial_==UINT64_MAX){ return 0; }
		const auto session=owner_.sessionId(p.channel,now);
		if(!session || !coordinator_.fidoGeneration()){ return 0; }
		cancel(); const auto target=++serial_;
		const auto attempt=owner_.beginReauth(p.channel,ManagerOperation::ExportHistoryBackup,target,now);
		if(!attempt){ return 0; }
		peer_=p; session_=session; revision_=revision; id_=id; started_=now; target_=target; attempt_=attempt; fido_=coordinator_.fidoGeneration(); return attempt;
	}
public:
	bool authorized(const ManagerHttpPeer& p,std::uint32_t now){
		return same(p) && live(now) && attempt_ && owner_.authenticationResponseValid(p.channel,attempt_,now);
	}
	std::uint32_t begin(const ManagerHttpPeer& p,std::uint32_t revision,std::uint32_t id,std::uint32_t now){ return id?beginTarget(p,revision,id,now):0; }
	std::uint32_t beginWhole(const ManagerHttpPeer& p,std::uint32_t revision,std::uint32_t now){ return beginTarget(p,revision,0,now); }
	// 全画像の照合は単一世代と異なる予約として扱い、再認証を一度だけ消費する。
	template<class Payload,class Clock,class Guard> bool matchWhole(const ManagerHttpPeer& p,const Payload& backup,Clock clock,Guard permit){
		if(busy_ || id_){ return false; }
		busy_=true; struct Reset { bool& busy; ~Reset(){ busy=false; } } reset{busy_};
		const auto now=clock();
		if(!same(p)){ return false; }
		if(!live(now) || !permit() || !authorized(p,now) || !owner_.admit(p.channel,ManagerOperation::ExportHistoryBackup,target_,false,now)){ cancel(); return false; }
		const auto ticket=coordinator_.beginRead(now);
		if(!ticket){ cancel(); return false; }
		const auto guard=[&](){ return live(clock()) && permit(); };
		const bool matched=store_.matchesCommittedHistory({device_,p.channel,revision_},backup,guard);
		const bool released=coordinator_.finishRead(ticket);
		const bool ok=matched && released && guard(); cancel(); return ok;
	}
	// 呼出し側の固定作業領域を使い、失敗・成功の双方で消去する。再認証は一度だけ消費する。
	template<class Clock,class Sink> bool withEntry(const ManagerHttpPeer& p,Entry& scratch,Clock clock,Sink sink){
		if(busy_){ return false; }
		busy_=true; Clear clear{scratch,busy_}; wipe(scratch);
		if(!id_){ return false; }
		const auto now=clock();
		if(!same(p)){ return false; }
		if(!live(now)){ cancel(); return false; }
		if(!authorized(p,now) || !owner_.admit(p.channel,ManagerOperation::ExportHistoryBackup,target_,false,now)){ cancel(); return false; }
		const auto ticket=coordinator_.beginRead(now);
		if(!ticket){ cancel(); return false; }
		const auto guard=[&](){ return live(clock()); };
		const bool read=store_.readCommittedHistoryEntry({device_,p.channel,revision_},id_,scratch,guard);
		const bool encrypted=read && guard() && sink(static_cast<const Entry&>(scratch)) && guard();
		const bool released=coordinator_.finishRead(ticket);
		const bool ok=encrypted && released && guard(); cancel(); return ok;
	}
};
}
