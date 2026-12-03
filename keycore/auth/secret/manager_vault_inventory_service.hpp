#pragma once
#include "manager_vault_inventory.hpp"
#include "manager_secret_lifecycle.hpp"
#include <keycore/manager_http_peer.hpp>
#include <keycore/manager_write_coordinator.hpp>
namespace keycore {
// 検証済みUSB/HTTPS経路・所有者・保存庫解除・共通書込み排他を接続する内部サービス。
// Validatorとcandidateは0032の信頼済み内部処理が供給する。平文や照合表をHTTPへ直接返さない。
// 全依存は同じManagerAccessと所有者セッションに属し、単一実行文脈でコールバックを再入させない。
template<std::size_t N,std::size_t Count,std::size_t Capacity,std::uint32_t Id,std::size_t Page,class Backend,class Auth,class Anchor,class Virgin> class ManagerVaultInventoryService {
	using Record=VaultInventoryRecord<N,Count,Capacity,Id,Page,Backend,Auth,Anchor,Virgin>;
	ManagerAccess& access_;
	ManagerOwnerSession& owner_;
	ManagerWriteCoordinator& coordinator_;
	ManagerSecretLifecycle& lifecycle_;
	Record& record_;
	bool peer(const ManagerHttpPeer& p) const{ return coordinator_.usesAccess(access_) && access_.mode()==ManagerMode::Secure && p.usbManagement && p.channel && p.transport==ManagerTransport::VerifiedHttps && p.generation==access_.generation(); }
public:
	ManagerVaultInventoryService(ManagerAccess& access,ManagerOwnerSession& owner,ManagerWriteCoordinator& coordinator,ManagerSecretLifecycle& lifecycle,Record& record):access_(access),owner_(owner),coordinator_(coordinator),lifecycle_(lifecycle),record_(record){}
	ManagerVaultInventoryService(const ManagerVaultInventoryService&)=delete;
	ManagerVaultInventoryService& operator=(const ManagerVaultInventoryService&)=delete;
	// 平文の返却先は内部の一時バッファに限定し、事後の失効も含めて失敗時に消去する。
	template<class Clock,class Aead,class Validator> bool load(const ManagerHttpPeer& p,SecretBuffer<Capacity>& out,std::size_t& size,std::uint32_t& generation,Clock now,Aead& aead,Validator& validator){
		out.clear(); size=0; generation=0;
		if(!peer(p) || !owner_.admit(p.channel,ManagerOperation::ReadPasskeys,0,false,now())){ return false; }
		const auto session=owner_.sessionId(p.channel,now());
		const auto lock=coordinator_.beginRead(now()); if(!lock){ return false; }
		auto permit=[&](){ return peer(p) && session && owner_.sessionId(p.channel,now())==session; };
		const bool ok=lifecycle_.withManagerKeyGuarded(p.channel,now,permit,[&](const SecretBuffer<32>& dek,auto guard){ return record_.load(out,size,generation,dek,aead,validator,guard); });
		const bool finished=coordinator_.finishRead(lock);
		if(!ok || !finished){ out.clear(); size=0; generation=0; return false; }
		return true;
	}
	// 書込み許可は既存EditPasskeyMetadataに限定する。インポート・削除・認証情報の変更には使用しない。
	template<class Clock,class Aead,class Rng,class Validator> OwnerLogWrite replace(const ManagerHttpPeer& p,std::uint32_t expected,const SecretBuffer<Capacity>& candidate,std::size_t size,Clock now,Aead& aead,Rng& rng,Validator& validator){
		using W=OwnerLogWrite;
		if(!peer(p)){ return W::Denied; }
		ManagerWriteTarget target{};
		if(!coordinator_.reserveNew(ManagerWriteKind::EditPasskeyMetadata,p.channel,p.transport,now(),target)){ return W::Denied; }
		const auto lock=coordinator_.beginWrite(target,p.transport,now()); if(!lock){ coordinator_.cancelReservation(target); return W::Denied; }
		auto permit=[&](){ return peer(p) && coordinator_.canContinue(lock,now()); };
		W result=W::Denied;
		const bool ok=lifecycle_.withManagerKeyGuarded(p.channel,now,permit,[&](const SecretBuffer<32>& dek,auto guard){
			result=record_.replace(expected,candidate,size,dek,aead,rng,validator,guard);
			return result==W::Saved || result==W::Conflict;
		});
		const bool finished=coordinator_.finishWrite(lock);
		// 保存済みでも返却時の許可が失効した場合は成功を公開しない。再送ではなく再読込みを要求する。
		if(!finished || (!ok && result==W::Saved)){ return W::Uncertain; }
		return result;
	}
};
}
