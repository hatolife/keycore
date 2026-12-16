#pragma once
#include "manager_http_credential_provider.hpp"
#include "manager_inventory_export.hpp"
namespace keycore {
// 0024: 登録済みの所有者・保存庫を同じペアと書込み排他に接続する。
// 単一の実行文脈。信頼されたPortが検証済み論理チャネルの生存と単調時計を提供する。
// 初回登録後に（再）構築。所有者画像の読込みや起動時の排他に失敗した場合は閉鎖を維持する。
template<std::size_t N,std::size_t Count,std::size_t Capacity,std::uint32_t Id,
	class Pair,class Permit,class Virgin,class Port> class ManagerPairedVaultService {
	using Owner=ManagerOwnerStore<ManagerPairedOwnerView<Pair>,Permit,Virgin>;
	using Record=VaultPairedInventoryRecord<N,Count,Capacity,Id,Pair,Virgin>;
	ManagerAccess& access_; ManagerOwnerSession& session_; ManagerWriteCoordinator& coordinator_;
	ManagerSecretLifecycle& secrets_; Port& port_; Pair& pair_;
	ManagerPairedOwnerView<Pair> owners_; ManagerPairedDataView<Pair> data_;
	Owner owner_; ManagerHttpCredentialProvider<Owner,Port> provider_;
	std::uint32_t bootGeneration_=0;
	VaultPairedSnapshotStore<N,Count,Pair,Virgin> vault_; Record record_;
	ManagerPairedVaultInventoryService<N,Count,Capacity,Id,Pair,Virgin> inventory_;
	RecoveryInventoryExport<Capacity,Record> exporter_;
	ManagerWriteTarget pending_{};
	std::array<std::uint8_t,16> boot(std::uint32_t record){
		const auto generation=access_.generation();
		if(!generation || access_.mode()!=ManagerMode::Secure || !record || !session_.usesAccess(access_) || !coordinator_.usesOwner(access_,session_) ||
			!secrets_.usesOwner(access_,session_)){ return {}; }
		const auto ticket=coordinator_.beginRead(port_.clock());
		if(!ticket){ return {}; }
		RecoverySnapshot saved;
		const bool ok=owner_.loadRecovery(saved);
		if(!coordinator_.finishRead(ticket) || !ok || access_.mode()!=ManagerMode::Secure || access_.generation()!=generation){ return {}; }
		bootGeneration_=generation; return saved.binding.vault;
	}
public:
	ManagerPairedVaultService(ManagerAccess& access,ManagerOwnerSession& session,
		ManagerWriteCoordinator& coordinator,ManagerSecretLifecycle& secrets,Port& port,
		Pair& pair,Permit permit,Virgin virgin,std::uint8_t limit,
		const std::array<VaultSnapshotSpec,Count>& specs,std::uint32_t record):
		access_(access),session_(session),coordinator_(coordinator),secrets_(secrets),port_(port),pair_(pair),
		owners_(pair),data_(pair),owner_(owners_,permit,virgin,limit),provider_(session,coordinator,secrets,owner_,port,limit),
		vault_(data_,virgin,specs,boot(record),record),record_(vault_),inventory_(access,session,coordinator,secrets,record_),
		exporter_(access,session,coordinator,secrets,record_){}
	ManagerPairedVaultService(const ManagerPairedVaultService&)=delete;
	ManagerPairedVaultService& operator=(const ManagerPairedVaultService&)=delete;
	bool ready() const{ return bootGeneration_ && access_.generation()==bootGeneration_ && access_.mode()==ManagerMode::Secure && !pair_.commitUncertain(); }
	std::uint32_t clock(){ return port_.clock(); }
	bool connected(const ManagerHttpPeer& p){
		return ready() && p.connection && p.generation==access_.generation() &&
			access_.mode()==ManagerMode::Secure && provider_.connected(p);
	}
	void cancelExport(){ exporter_.cancel(); pending_={}; }
	void channelClosed(std::uint64_t channel){
		if(channel && channel==pending_.channel){ cancelExport(); }
		provider_.channelClosed(channel);
	}
	ManagerAttemptResult authenticate(const ManagerHttpPeer& p,std::uint32_t attempt,const std::uint8_t* password,std::size_t size){
		if(!connected(p)){ return ManagerAttemptResult::Denied; }
		return provider_.authenticate(p,attempt,password,size);
	}
	template<class Aead> bool unlockVault(const ManagerHttpPeer& p,const std::uint8_t* password,std::size_t size,Aead& aead){
		return connected(p) && provider_.unlockVault(p,password,size,aead);
	}
	bool permitResponse(const ManagerHttpPeer& p,std::uint32_t now){ return connected(p) && inventory_.permitResponse(p,now); }
	template<class Clock,class Aead> bool readInventory(const ManagerHttpPeer& p,SecretBuffer<Capacity>& out,
		std::size_t& size,std::uint32_t& generation,Clock now,Aead& aead){
		if(!connected(p) || !inventory_.readInventory(p,out,size,generation,now,aead) || !connected(p)){
			out.clear(); size=0; generation=0; return false;
		}
		return true;
	}
	template<class Clock,class Aead,class Rng> OwnerLogWrite editMetadata(const ManagerHttpPeer& p,std::uint32_t generation,
		const std::array<char,33>& id,const std::uint8_t* note,std::size_t n,const std::uint8_t* label,std::size_t l,
		Clock now,Aead& aead,Rng& rng){
		if(!connected(p)){ return OwnerLogWrite::Denied; }
		const auto result=inventory_.editMetadataGuarded(p,generation,id,note,n,label,l,now,aead,rng,[&](){ return connected(p); });
		return result==OwnerLogWrite::Saved && !connected(p)?OwnerLogWrite::Uncertain:result;
	}
	// バックアップは操作に束縛した個別の再認証を要求する。送信可能なのは暗号化・検証完了後のみ。
	ManagerWriteTarget prepareExport(const ManagerHttpPeer& p,std::uint32_t generation){
		if(!connected(p)){ return {}; }
		if(pending_.target && !coordinator_.reservationValid(pending_,clock())){ cancelExport(); }
		if(pending_.target){ return {}; }
		pending_=exporter_.prepare(p,generation,clock()); return pending_;
	}
	std::uint32_t beginExportReauth(const ManagerHttpPeer& p,const ManagerWriteTarget& target){
		if(!connected(p) || !target.target || !(pending_==target) || p.channel!=target.channel){ return 0; }
		return coordinator_.beginReauth(target,clock());
	}
	template<class Aead,class Seal> bool sealExport(const ManagerHttpPeer& p,const ManagerWriteTarget& target,Aead& aead,Seal seal){
		if(!connected(p) || !target.target || !(pending_==target) || p.channel!=target.channel){ return false; }
		pending_={};
		return exporter_.seal(p,[&](){ return clock(); },[&](const ManagerHttpPeer& peer){ return connected(peer); },aead,seal);
	}
};
}
