#pragma once
#include "manager_credential_auth.hpp"
#include "manager_owner_store.hpp"
#include "manager_secret_lifecycle.hpp"
#include <keycore/manager_http_peer.hpp>
namespace keycore {
// 単一実行文脈で所有者ストアを共有する。Portは検証済み接続と認証処理中のFlash排他・書込み許可を確認する。
// ログインと操作別再認証だけを行い、保存庫・機密キー機能を解除しない。
template<class Store,class Port> class ManagerHttpCredentialProvider {
	ManagerOwnerSession& session_;
	ManagerSecretLifecycle& secrets_;
	Store& store_;
	Port& port_;
	ManagerAttemptBudget<Store> budget_;
public:
	ManagerHttpCredentialProvider(ManagerOwnerSession& session,ManagerSecretLifecycle& secrets,Store& store,Port& port,std::uint8_t limit):session_(session),secrets_(secrets),store_(store),port_(port),budget_(store,limit){}
	ManagerHttpCredentialProvider(const ManagerHttpCredentialProvider&)=delete;
	ManagerHttpCredentialProvider& operator=(const ManagerHttpCredentialProvider&)=delete;
	std::uint32_t clock(){ return port_.clock(); }
	bool connected(const ManagerHttpPeer& peer){ return peer.channel && peer.usbManagement && peer.transport==ManagerTransport::VerifiedHttps && port_.connected(peer); }
	void channelClosed(std::uint64_t channel){ secrets_.channelClosed(channel); }
	ManagerAttemptResult authenticate(const ManagerHttpPeer& peer,std::uint32_t id,const std::uint8_t* password,std::size_t size){
		using R=ManagerAttemptResult;
		auto live=[&](std::uint64_t channel){ return channel==peer.channel && connected(peer) && port_.authenticationPermitted(peer); };
		auto now=[&](){ return clock(); };
		if(!live(peer.channel) || !session_.pendingAttempt(peer.channel,id,now())){ return R::Denied; }
		RecoverySnapshot record;
		if(!store_.loadRecovery(record)){ channelClosed(peer.channel); return R::StorageError; }
		const auto result=authenticateManagerCredential(session_,budget_,peer.channel,id,now,live,record.owner.credential,password,size);
		if(result==R::StorageError || result==R::VerifyError || !live(peer.channel)){ channelClosed(peer.channel); }
		return result;
	}
};
}
