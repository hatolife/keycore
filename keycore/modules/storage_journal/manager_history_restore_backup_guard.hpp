#pragma once
#include <manager_history_backup_source.hpp>
#include <manager_history_restore_context.hpp>
namespace keycore {
// 上書き先の事前バックアップを確定履歴と照合する内部専用境界。暗号文の完全性検証は信頼済み復号器の責務。
// PCのファイル保存や全履歴バックアップを保証しない。空き枠追加はこの単一世代用確認の対象外とする。
template<class Store> class ManagerHistoryRestoreBackupGuard {
	using Entry=typename Store::CommittedEntry;
	Store& store_;
	ManagerAccess& access_;
	ManagerOwnerSession& owner_;
	ManagerWriteCoordinator& coordinator_;
	const std::uint64_t device_;
	ManagerHistoryBackupSource<Store> source_;
	ManagerHistoryRestoreContext context_{};
	std::uint64_t fido_=0;
	std::uint32_t started_=0;
	bool confirmed_=false,busy_=false;
	static constexpr std::uint32_t Timeout=30000u;
	static void wipe(Entry& bytes){ volatile std::uint8_t* p=bytes.data(); for(std::size_t i=0;i<bytes.size();++i){ p[i]=0; } }
	bool live(std::uint32_t now){ return context_.valid() && context_.destination && now-started_<Timeout && access_.mode()==ManagerMode::Secure && access_.generation()==context_.generation && owner_.sessionId(context_.channel,now)==context_.session && coordinator_.fidoGeneration()==fido_ && store_.revision()==context_.revision; }
	bool same(const ManagerHttpPeer& p) const{ return p.channel==context_.channel && p.generation==context_.generation && p.usbManagement && p.transport==ManagerTransport::VerifiedHttps; }
public:
	ManagerHistoryRestoreBackupGuard(Store& store,ManagerAccess& access,ManagerOwnerSession& owner,ManagerWriteCoordinator& coordinator,std::uint64_t device):store_(store),access_(access),owner_(owner),coordinator_(coordinator),device_(device),source_(store,access,owner,coordinator,device){}
	ManagerHistoryRestoreBackupGuard(const ManagerHistoryRestoreBackupGuard&)=delete;
	ManagerHistoryRestoreBackupGuard& operator=(const ManagerHistoryRestoreBackupGuard&)=delete;
	void cancel(){ source_.cancel(); context_={}; fido_=started_=0; confirmed_=false; }
	void channelClosed(std::uint64_t channel){ if(channel && context_.channel==channel){ cancel(); } }
	// 旧画像確認にも既存ExportBackup専用の再認証を要求する。新しい確認は以前の確認を失効させる。
	std::uint32_t begin(const ManagerHttpPeer& p,std::uint32_t revision,std::uint32_t destination,std::uint32_t now){
		if(busy_){ return 0; } cancel();
		if(!destination || revision!=store_.revision()){ return 0; }
		const auto attempt=source_.begin(p,revision,destination,now); if(!attempt){ return 0; }
		context_={device_,p.channel,p.generation,owner_.sessionId(p.channel,now),revision,destination}; fido_=coordinator_.fidoGeneration(); started_=now;
		if(!live(now)){ cancel(); return 0; } return attempt;
	}
	// 完全性確認済み旧KCEを一度だけ借り、実Flashの同じ改訂・IDの全バイトと照合する。
	template<class Clock,class Trust,class Decrypt> bool verify(const ManagerHttpPeer& p,Entry& scratch,Clock clock,Trust trusted,Decrypt decrypt){
		if(busy_){ return false; }
		busy_=true; struct Clear { Entry& entry; bool& busy; ~Clear(){ wipe(entry); busy=false; } } clear{scratch,busy_};
		wipe(scratch);
		if(confirmed_ || !same(p) || !live(clock()) || !trusted()){ cancel(); return false; }
		bool visited=false,duplicate=false,matched=false;
		const bool decoded=decrypt([&](const Entry& backup){
			if(visited){ duplicate=true; return false; } visited=true;
			if(&backup==&scratch || !live(clock()) || !trusted()){ return false; }
			matched=source_.withEntry(p,scratch,clock,[&](const Entry& current){ return trusted() && live(clock()) && current==backup; });
			return matched;
		});
		if(!decoded || !visited || duplicate || !matched || !live(clock()) || !trusted()){ cancel(); return false; }
		confirmed_=true; started_=clock(); return true;
	}
	// 予約・確定・書込み各段階で再評価する。期限切れや失効した確認を復活させない。
	template<class Trust> bool allowed(const ManagerHistoryRestoreContext& context,std::uint32_t now,Trust trusted){
		if(!confirmed_){ return false; }
		if(!live(now) || !trusted()){ cancel(); return false; }
		return context==context_;
	}
};
}
