#pragma once
#include "manager_credential_auth.hpp"
#include "manager_owner_store.hpp"
#include "manager_secret_lifecycle.hpp"
#include <keycore/manager_http_peer.hpp>
#include <keycore/manager_write_coordinator.hpp>
namespace keycore {
// 単一実行文脈で所有者ストアを共有する。Portは検証済み接続と認証処理中のFlash排他・書込み許可を確認する。
// 通常ログインと操作別再認証は鍵を保持しない。保存庫の明示解除は同じ試行制限で再照合する。
template<class Store,class Port> class ManagerHttpCredentialProvider {
	ManagerOwnerSession& session_;
	ManagerWriteCoordinator& coordinator_;
	ManagerSecretLifecycle& secrets_;
	Store& store_;
	Port& port_;
	ManagerAttemptBudget<Store> budget_;
	std::uint64_t unlockSerial_=0;
	struct Ticket { ManagerWriteCoordinator& coordinator; std::uint64_t id; bool accepted=false; ~Ticket(){ coordinator.finishAuthentication(id,accepted); } };
public:
	ManagerHttpCredentialProvider(ManagerOwnerSession& session,ManagerWriteCoordinator& coordinator,ManagerSecretLifecycle& secrets,Store& store,Port& port,std::uint8_t limit):session_(session),coordinator_(coordinator),secrets_(secrets),store_(store),port_(port),budget_(store,limit){}
	ManagerHttpCredentialProvider(const ManagerHttpCredentialProvider&)=delete;
	ManagerHttpCredentialProvider& operator=(const ManagerHttpCredentialProvider&)=delete;
	std::uint32_t clock(){ return port_.clock(); }
	bool connected(const ManagerHttpPeer& peer){ return peer.channel && peer.usbManagement && peer.transport==ManagerTransport::VerifiedHttps && port_.connected(peer); }
	void channelClosed(std::uint64_t channel){ coordinator_.channelClosed(channel); secrets_.channelClosed(channel); }
	ManagerAttemptResult authenticate(const ManagerHttpPeer& peer,std::uint32_t id,const std::uint8_t* password,std::size_t size){
		using R=ManagerAttemptResult;
		auto now=[&](){ return clock(); };
		if(!connected(peer) || !session_.pendingAttempt(peer.channel,id,now())){ return R::Denied; }
		const auto ticket=coordinator_.beginAuthentication(peer.channel,peer.transport,id,now()); if(!ticket){ return R::Busy; }
		Ticket lease{coordinator_,ticket};
		auto live=[&](std::uint64_t channel){ return channel==peer.channel && connected(peer) && coordinator_.canContinue(ticket,now()) && port_.authenticationPermitted(peer); };
		if(!live(peer.channel)){ return R::Denied; }
		RecoverySnapshot record;
		if(!store_.loadRecovery(record)){ channelClosed(peer.channel); return R::StorageError; }
		const auto result=authenticateManagerCredential(session_,budget_,peer.channel,id,now,live,record.owner.credential,password,size);
		lease.accepted=result==R::Accepted && live(peer.channel);
		if(result==R::StorageError || result==R::VerifyError || !live(peer.channel)){ channelClosed(peer.channel); }
		return result;
	}
	// 解除の再認証対象は内部で発行し、通信側から指定させない。復号鍵はリースの外へ返さない。
	template<class Aead> bool unlockVault(const ManagerHttpPeer& peer,const std::uint8_t* password,std::size_t size,Aead& aead){
		auto now=[&](){ return clock(); };
		if(!connected(peer) || !session_.authenticated(peer.channel,now()) || unlockSerial_==UINT64_MAX){ return false; }
		const auto target=++unlockSerial_; const auto op=ManagerOperation::UnlockVault;
		const auto id=session_.beginReauth(peer.channel,op,target,now()); if(!id){ return false; }
		const auto ticket=coordinator_.beginAuthentication(peer.channel,peer.transport,id,now());
		if(!ticket){ session_.cancelReauth(peer.channel,op,target); return false; }
		Ticket lease{coordinator_,ticket};
		auto live=[&](std::uint64_t channel){ return channel==peer.channel && connected(peer) && coordinator_.canContinue(ticket,now()) && port_.authenticationPermitted(peer); };
		if(!live(peer.channel)){ session_.cancelReauth(peer.channel,op,target); return false; }
		secrets_.lockManager(); RecoverySnapshot record;
		if(!store_.loadRecovery(record)){ channelClosed(peer.channel); return false; }
		SecretBuffer<32> wrapping;
		const auto result=authenticateManagerCredential(session_,budget_,peer.channel,id,now,live,record.owner.credential,password,size,&wrapping);
		if(result!=ManagerAttemptResult::Accepted){ session_.cancelReauth(peer.channel,op,target); if(result==ManagerAttemptResult::StorageError || result==ManagerAttemptResult::VerifyError || !live(peer.channel)){ channelClosed(peer.channel); } return false; }
		if(!session_.admit(peer.channel,op,target,false,now()) || !live(peer.channel)){ return false; }
		VaultKeySlots slots;
		if(!decodeVaultSlots(slots,record.binding,record.owner.keys.data(),record.owner.keys.size())){ channelClosed(peer.channel); return false; }
		lease.accepted=secrets_.unlockManager(peer.channel,now,[&](){ return live(peer.channel); },[&](SecretBuffer<32>& dek){ return unwrapVaultKey(dek,slots.owner,record.binding,wrapping,aead); });
		return lease.accepted;
	}
};
}
