#pragma once
#include "manager_client_gate.hpp"
#include "../secret/secret_lease.hpp"
namespace keycore {
// Paired専用の短時間解除。登録済み証明書だけで解除を成立させない。
// Approvalは対象を固定して消費済みの明示解除許可、LoadKeyはその対象専用の鍵取得とする。
// Secureの鍵保持を移送しない。製品の保護鍵取得と明示承認の実装は別途接続する。
template<std::size_t Slots> class ManagerClientUnlock {
	using Registry=ManagerClientRegistry<Slots>;
	ManagerAccess& access_;
	SecretLease<32> key_;
	ManagerClientPeer peer_{};
	ManagerClientScope scope_{};
	std::uint64_t serial_=0,lease_=0;
	bool validPeer(const ManagerClientPeer& p) const{ return p.channel && p.generation && p.transport==ManagerTransport::PairedEncrypted && p.generation==access_.generation() && access_.mode()==ManagerMode::Paired; }
	bool same(const ManagerClientPeer& p,ManagerClientResource kind,std::uint64_t record) const{ return validPeer(p) && p.channel==peer_.channel && p.generation==peer_.generation && p.fingerprint==peer_.fingerprint && kind==scope_.resource && record==scope_.record; }
	template<class Live,class Load> bool registered(const ManagerClientPeer& p,ManagerClientScope& scope,Live live,Load load){ typename Registry::Image image{}; return validPeer(p) && live(p) && load(image) && Registry::find(image,p.fingerprint,scope); }
	template<class Live,class Load> bool current(Live live,Load load){ ManagerClientScope actual; return registered(peer_,actual,live,load) && managerClientScopeAllows(actual,{scope_,peer_.channel,peer_.generation},peer_.channel,peer_.generation); }
public:
	explicit ManagerClientUnlock(ManagerAccess& access):access_(access){}
	ManagerClientUnlock(const ManagerClientUnlock&)=delete;
	ManagerClientUnlock& operator=(const ManagerClientUnlock&)=delete;
	void lock(){ key_.lock(); peer_={}; scope_={}; lease_=0; }
	void channelClosed(std::uint64_t channel){ if(channel && peer_.channel==channel){ lock(); } }
	template<class Live,class Load> bool poll(std::uint32_t now,Live live,Load load){ if(!lease_ || !current(live,load) || !key_.poll(peer_.generation,now)){ lock(); return false; } return true; }
	template<class Clock,class Live,class Load,class Approval,class LoadKey> bool unlock(const ManagerClientPeer& peer,ManagerClientResource kind,std::uint64_t record,SecretLeaseLimits limits,Clock now,Live live,Load load,Approval approved,LoadKey loadKey){
		lock(); ManagerClientScope scope;
		if(serial_==UINT64_MAX || !limits.valid() || limits.maximum>300000u || !registered(peer,scope,live,load) || scope.resource!=kind || scope.record!=record){ return false; }
		peer_=peer; scope_=scope;
		const auto guard=[&](){ return current(live,load) && approved(peer_,scope_); };
		if(!key_.unlock(peer_.generation,limits,now,guard,[&](SecretBuffer<32>& key){ return loadKey(scope_,key); })){ lock(); return false; }
		lease_=++serial_; return true;
	}
	// 参照だけで無操作期限を更新しない。登録の変更や切断時は保持鍵を破棄する。
	template<class Live,class Load> std::uint64_t lease(const ManagerClientPeer& peer,ManagerClientResource kind,std::uint64_t record,std::uint32_t now,Live live,Load load){ if(!poll(now,live,load) || !same(peer,kind,record)){ return 0; } return lease_; }
	// 実データ操作のguardを鍵寿命と対象へ拘束する。鍵ポインタの保持・再入は禁止する。
	template<class Clock,class Live,class Load,class Permit,class Use> bool use(const ManagerClientPeer& peer,ManagerClientResource kind,std::uint64_t record,std::uint64_t expected,Clock now,Live live,Load load,Permit permit,Use useKey){
		if(!expected || lease(peer,kind,record,now(),live,load)!=expected){ return false; }
		bool valid=true; const auto guard=[&](){ if(valid){ valid=lease_==expected && same(peer,kind,record) && permit() && current(live,load) && key_.poll(peer_.generation,now()); } return valid; };
		const bool ok=key_.use(peer_.generation,now,guard,[&](const SecretBuffer<32>& key){ return useKey(key,guard); });
		if(!ok){ lock(); } return ok;
	}
};
}
