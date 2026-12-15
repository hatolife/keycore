#pragma once
#include "manager_vault_inventory_service.hpp"
namespace keycore {
// 暗号化バックアップの内部入力専用。通常のHTTP一覧・製品復元・認証情報の輸出には使用しない。
// 公開部分も個人情報。消費側は同期で暗号化し、成功確定までは送信・保存しない。
template<std::size_t Capacity,class Record> class RecoveryInventoryExport {
	ManagerAccess& access_; ManagerOwnerSession& owner_; ManagerWriteCoordinator& coordinator_;
	ManagerSecretLifecycle& lifecycle_; Record& record_;
	struct Selection {
		ManagerWriteTarget target; std::uint32_t session,generation; std::uint64_t unlock;
	};
	Selection selection_{};
	bool eligible(const ManagerHttpPeer& p) const{
		return owner_.usesAccess(access_) && coordinator_.usesOwner(access_,owner_) && lifecycle_.usesOwner(access_,owner_) &&
			p.connection && p.channel && p.usbManagement && p.transport==ManagerTransport::VerifiedHttps &&
			p.generation==access_.generation() && access_.mode()==ManagerMode::Secure;
	}
public:
	RecoveryInventoryExport(ManagerAccess& access,ManagerOwnerSession& owner,ManagerWriteCoordinator& coordinator,
		ManagerSecretLifecycle& lifecycle,Record& record):
		access_(access),owner_(owner),coordinator_(coordinator),lifecycle_(lifecycle),record_(record){}
	RecoveryInventoryExport(const RecoveryInventoryExport&)=delete;
	RecoveryInventoryExport& operator=(const RecoveryInventoryExport&)=delete;
	~RecoveryInventoryExport(){ cancel(); }
	void cancel(){ if(selection_.target.target){ coordinator_.cancelReservation(selection_.target); selection_={}; } }
	ManagerWriteTarget prepare(const ManagerHttpPeer& p,std::uint32_t generation,std::uint32_t now){
		if(!eligible(p) || !generation || selection_.target.target){ return {}; }
		const auto session=owner_.sessionId(p.channel,now); const auto unlock=lifecycle_.managerLease(p.channel,now);
		ManagerWriteTarget target{};
		if(!session || !unlock || !coordinator_.reserveNew(ManagerWriteKind::ExportInventory,p.channel,p.transport,now,target)){ return {}; }
		selection_={target,session,generation,unlock}; return target;
	}
	// 予約とは別のTCP要求でも同一論理チャネル・同一世代に限定する。切断/失効した出力は破棄する。
	template<class Clock,class Live,class Aead,class Seal> bool seal(ManagerHttpPeer p,Clock now,Live live,Aead& aead,Seal encrypt){
		const auto s=selection_; selection_={};
		if(!s.target.target){ return false; }
		auto current=[&](){ return eligible(p) && p.channel==s.target.channel && p.generation==s.target.generation &&
			live(p) && owner_.sessionId(p.channel,now())==s.session && lifecycle_.managerLease(p.channel,now())==s.unlock; };
		if(!current() || !coordinator_.reservationValid(s.target,now())){ coordinator_.cancelReservation(s.target); return false; }
		const auto lock=coordinator_.beginWrite(s.target,p.transport,now());
		if(!lock){ coordinator_.cancelReservation(s.target); return false; }
		auto permit=[&](){ return current() && coordinator_.canContinue(lock,now()); };
		const bool ok=lifecycle_.withManagerKeyGuarded(p.channel,now,permit,[&](const SecretBuffer<32>& key,auto guard){
			SecretBuffer<Capacity> doc; std::size_t n=0; std::uint32_t generation=0; InventoryMetadataValidator validator(nullptr,true);
			if(!record_.load(doc,n,generation,key,aead,validator,guard) || generation!=s.generation || !guard()){ return false; }
			inventory_schema_detail::Document d(doc.data(),n);
			if(!d.read() || !inventory_schema_detail::schema(d,true)){ return false; }
			const auto inv=d.get(1,"inventory"); const auto size=d.length(inv);
			if(!size || size>Capacity || !guard()){ return false; }
			SecretBuffer<Capacity> section; std::memcpy(section.data(),d.data(inv),size); doc.clear();
			return guard() && encrypt(static_cast<const SecretBuffer<Capacity>&>(section),size,guard) && guard();
		});
		const bool finished=coordinator_.finishWrite(lock);
		return ok && finished && current();
	}
};
}
