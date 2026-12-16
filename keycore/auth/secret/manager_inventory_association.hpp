#pragma once
#include "manager_inventory_import.hpp"
#include "manager_vault_inventory_service.hpp"
#include <keycore/manager_recovery_device_id.hpp>
#include <mbedtls/constant_time.h>
namespace keycore {
namespace recovery_inventory_detail {
using Id=std::array<char,33>;
inline bool validId(const Id& id){
	if(id.back()){ return false; }
	for(unsigned i=0;i<32;++i){ const auto c=id[i]; if(!((c>='0'&&c<='9')||(c>='a'&&c<='f'))){ return false; } }
	return true;
}
// 既存の認証済み照合を持つ一行だけを移行する。台帳の内部照合表は公開しない。
// 出力は呼出し元の専用一時バッファ。検証済みの候補以外を保存層に渡さない。
template<std::size_t C> bool associate(SecretBuffer<C>& out,std::size_t& size,const std::uint8_t* p,std::size_t n,
	const Id& selected,const RecoveryDeviceId& recovery){
	using namespace inventory_schema_detail;
	size=0;
	Document d(p,n); RecoveryDeviceIdText encoded;
	if(!validId(selected) || !encodeRecoveryDeviceId(encoded,recovery) || !d.read() || !schema(d,true)){ return false; }
	const auto inv=d.get(1,"inventory"),items=d.get(inv,"items"),links=d.get(inv,"replacements"),ids=d.get(inv,"device_ids");
	const bool migrate=d.type(d.get(inv,"version"))=='1';
	unsigned item=0;
	for(unsigned i=items+1;i<d.next(items);i=d.next(i)){
		if(d.literal(d.get(i,"id"),selected.data())){ item=i; break; }
	}
	if(!item || !d.literal(d.get(item,"source"),"device") || !d.literal(d.get(item,"presence"),"present") ||
		!d.literal(d.get(item,"kind"),"fido2-discoverable") || recoveryDeviceAssociation(d,inv,item,recovery)!=DeviceAssociation::Missing){ return false; }
	std::size_t used=0;
	auto append=[&](const void* src,std::size_t len){
		if(len>C-used){ return false; }
		std::memcpy(out.data()+used,src,len); used+=len; return true;
	};
	auto ascii=[&](const char* s){ return append(s,std::strlen(s)); };
	auto token=[&](unsigned i){ return i && append(d.data(i),d.length(i)); };
	if(!ascii("{\"version\":1,\"inventory\":{\"version\":4,\"items\":[")){ return false; }
	for(unsigned i=items+1;i<d.next(items);i=d.next(i)){
		if(i!=items+1 && !ascii(",")){ return false; }
		if(migrate){
			if(!append(d.data(i),d.length(i)-1) || !ascii(",\"display_label\":\"\"}")){ return false; }
		}else if(!token(i)){ return false; }
	}
	if(!ascii("],\"replacements\":") || !(links?token(links):ascii("{}")) || !ascii(",\"device_ids\":{")){ return false; }
	if(ids && d.count(ids) && (!append(d.data(ids)+1,d.length(ids)-2) || !ascii(","))){ return false; }
	if(!token(d.get(item,"id")) || !ascii(":\"") || !append(encoded.data(),36) || !ascii("\"}},\"bindings\":") ||
		!token(d.get(1,"bindings")) || !ascii(",\"key_check\":") || !token(d.get(1,"key_check")) || !ascii("}")){ return false; }
	size=used; return true;
}
// 同一世代でも元文書が一致しなければ拒否する。書込み候補はCM照合済みの借用バッファに固定する。
struct Transition {
	const std::uint8_t* before; std::size_t oldSize;
	const std::uint8_t* after; std::size_t newSize;
	bool valid(const std::uint8_t* p,std::size_t n) const{ return InventoryMetadataValidator(nullptr,true).valid(p,n); }
	bool transition(const std::uint8_t* p,std::size_t n,const std::uint8_t* q,std::size_t m) const{
		return n==oldSize && m==newSize && q==after && mbedtls_ct_memcmp(p,before,n)==0;
	}
};
}
// 内部専用。個体ID・内部個体値・保存庫鍵・CM借用行をHTTPから受け取るAPIは設けない。
// 呼出し側は同じ保護保存・接続のlive判定を供給し、単一実行文脈で処理する。
template<std::size_t Capacity,class Record,class Provider,class DeviceStore> class ManagerRecoveryAssociation {
	using Id=recovery_inventory_detail::Id;
	ManagerAccess& access_; ManagerOwnerSession& owner_; ManagerWriteCoordinator& coordinator_;
	ManagerSecretLifecycle& lifecycle_; ManagerCmSession<Provider>& cm_; Provider& provider_;
	Record& record_; DeviceStore& store_;
	const std::array<std::uint8_t,16> vault_;
	const std::array<std::uint8_t,32> device_;
	const ManagerPasskeyText name_;
	struct Selection {
		ManagerHttpPeer peer; ManagerWriteTarget target; ManagerPasskeyInfo info; Id id;
		std::uint32_t generation,session,index;
		std::uint64_t lease,grant,unlock;
	};
	Selection pending_{};
	SecretBuffer<32> importTag_;
	bool sameContext() const{
		return owner_.usesAccess(access_) && coordinator_.usesOwner(access_,owner_) && lifecycle_.usesOwner(access_,owner_) &&
			cm_.usesContext(access_,owner_,coordinator_,provider_);
	}
public:
	ManagerRecoveryAssociation(ManagerAccess& access,ManagerOwnerSession& owner,ManagerWriteCoordinator& coordinator,
		ManagerSecretLifecycle& lifecycle,ManagerCmSession<Provider>& cm,Provider& provider,Record& record,DeviceStore& store,
		const std::array<std::uint8_t,16>& vault,const std::array<std::uint8_t,32>& device,const ManagerPasskeyText& name):
		access_(access),owner_(owner),coordinator_(coordinator),lifecycle_(lifecycle),cm_(cm),provider_(provider),
		record_(record),store_(store),vault_(vault),device_(device),name_(name){}
	ManagerRecoveryAssociation(const ManagerRecoveryAssociation&)=delete;
	ManagerRecoveryAssociation& operator=(const ManagerRecoveryAssociation&)=delete;
	~ManagerRecoveryAssociation(){ cancel(); }
	void poll(std::uint32_t now){
		const auto& s=pending_;
		if(s.target.target && (!coordinator_.reservationValid(s.target,now) ||
			!cm_.stillAuthorizedLease(s.peer,s.session,s.lease,s.grant,now) ||
			lifecycle_.managerLease(s.peer.channel,now)!=s.unlock)){ cancel(); }
	}
	void channelClosed(std::uint64_t channel){ if(channel && pending_.peer.channel==channel){ cancel(); } }
	void cancel(){ importTag_.clear(); if(pending_.target.target){ coordinator_.cancelReservation(pending_.target); pending_={}; } }
private:
	ManagerWriteTarget reserve(ManagerWriteKind kind,ManagerHttpPeer peer,std::uint32_t generation,const Id& id,ManagerPasskeyInfo info,
		std::uint32_t index,bool confirmed,std::uint32_t now){
		poll(now);
		if(pending_.target.target || !sameContext() || !confirmed || !peer.connection || !generation || generation==0xffffffffu ||
			!info.revision || info.existing>1024 || (kind!=ManagerWriteKind::RecheckPasskeyMetadata && index>=info.existing) || !recovery_inventory_detail::validId(id)){ return {}; }
		const auto session=owner_.sessionId(peer.channel,now);
		const auto lease=cm_.lease(peer,session,now),grant=cm_.grantFor(session,now),unlock=lifecycle_.managerLease(peer.channel,now);
		ManagerWriteTarget target{};
		if(!session || !lease || !grant || !unlock || !coordinator_.reserveNew(kind,peer.channel,peer.transport,now,target)){ return {}; }
		pending_={peer,target,info,id,generation,session,index,lease,grant,unlock};
		return target;
	}
public:
	// 読み出した公開台帳と同じ保護Store・認証世代・CM一覧への予約だけを操作する。
	template<class View> bool matchesView(const View& v,const ManagerWriteTarget& target,const ManagerSecretLifecycle& lifecycle,
		const ManagerCmSession<Provider>& cm,const Record& record,const DeviceStore& store,const std::array<std::uint8_t,16>& vault,
		const std::array<std::uint8_t,32>& device,const ManagerPasskeyText& name){
		const auto& s=pending_;
		return sameContext() && &lifecycle_==&lifecycle && &cm_==&cm && &record_==&record && &store_==&store &&
			vault_==vault && device_==device && name_==name && target.target && s.target==target &&
			s.peer.channel==v.peer.channel && s.peer.generation==v.peer.generation && v.generation==s.generation &&
			s.session==v.session && s.unlock==v.unlock && s.lease==v.lease && s.grant==v.grant && s.info==v.catalog;
	}
	bool reserved(const ManagerWriteTarget& target,std::uint32_t now){
		poll(now); return target.target && pending_.target==target;
	}
	std::uint32_t beginReauth(const ManagerWriteTarget& target,std::uint32_t now){
		return reserved(target,now)?coordinator_.beginReauth(target,now):0;
	}
	bool awaiting(const ManagerWriteTarget& target,std::uint32_t attempt,std::uint32_t now){
		return reserved(target,now) && owner_.pendingAttempt(target.channel,attempt,now);
	}
	void discard(const ManagerWriteTarget& target){ if(target.target && pending_.target==target){ cancel(); } }
	// 明示選択を予約に固定。個別の再認証と新しい物理承認は共通Coordinatorで別途取得する。
	ManagerWriteTarget prepare(ManagerHttpPeer peer,std::uint32_t generation,const Id& id,ManagerPasskeyInfo info,
		std::uint32_t index,bool confirmed,std::uint32_t now){
		return reserve(ManagerWriteKind::AssociateRecoveryDevice,peer,generation,id,info,index,confirmed,now);
	}
	// 既知の一件だけを明示的に再照合。全件取得不能は「未確認」変更の根拠にしない。
	template<class Clock> ManagerWriteTarget prepareRecheck(ManagerHttpPeer peer,std::uint32_t generation,const Id& id,
		bool confirmed,Clock now){
		poll(now());
		if(pending_.target.target || !sameContext() || !generation || !confirmed || !peer.connection ||
			!recovery_inventory_detail::validId(id)){ return {}; }
		const auto session=owner_.sessionId(peer.channel,now());
		const auto lease=cm_.lease(peer,session,now()),grant=cm_.grantFor(session,now());
		if(!lease || !grant || !lifecycle_.managerLease(peer.channel,now())){ return {}; }
		const auto lock=coordinator_.beginRead(now()); if(!lock){ return {}; }
		ManagerPasskeyInfo info{}; const bool ok=provider_.info(grant,info);
		if(!coordinator_.finishRead(lock) || !ok || !cm_.stillAuthorizedLease(peer,session,lease,grant,now())){ return {}; }
		return reserve(ManagerWriteKind::RecheckPasskeyMetadata,peer,generation,id,info,0,true,now());
	}
	// 一覧で明示選択した一行だけを取り込む。本文に台帳IDやRP/アカウントを受け取らない。
	template<class Route,class Clock,class Random> ManagerWriteTarget prepareImport(Route& route,ManagerHttpPeer peer,
		std::uint32_t generation,std::uint64_t view,std::uint32_t index,bool confirmed,Clock now,Random& random){
		poll(now());
		if(pending_.target.target || !generation || !view || !confirmed || !peer.connection ||
			!sameContext() || !route.usesCm(access_,owner_,cm_)){ return {}; }
		const auto session=owner_.sessionId(peer.channel,now());
		const auto lease=cm_.lease(peer,session,now()),grant=cm_.grantFor(session,now());
		if(!lease || !grant || !lifecycle_.managerLease(peer.channel,now())){ return {}; }
		ManagerPasskeyInfo info{}; SecretBuffer<32> tag; bool seen=false,ok=false;
		const auto selected=route.inspectSelected(peer,view,index,now(),[&](const ManagerCmRecord& row){
			ok=false; if(seen){ return false; }
			seen=true; ok=recovery_inventory_detail::selection(tag,row); return ok;
		},&info);
		if(selected!=ManagerPasskeyResult::Ok || !seen || !ok || index>=info.existing || !cm_.stillAuthorizedLease(peer,session,lease,grant,now())){ return {}; }
		SecretBuffer<16> bytes;
		if(!random(bytes.data(),16) || !inventory_binding_detail::nonzero(bytes.data(),16) ||
			!cm_.stillAuthorizedLease(peer,session,lease,grant,now())){ return {}; }
		Id id{}; const char hex[]="0123456789abcdef";
		for(unsigned i=0;i<16;++i){ id[i*2]=hex[bytes.data()[i]>>4]; id[i*2+1]=hex[bytes.data()[i]&15]; }
		auto target=reserve(ManagerWriteKind::ImportPasskeyMetadata,peer,generation,id,info,index,true,now());
		if(target.target){ std::memcpy(importTag_.data(),tag.data(),32); }
		return target;
	}
	template<class Clock,class Live,class Aead,class Rng> OwnerLogWrite commit(ManagerHttpPeer peer,Clock now,Live live,Aead& aead,Rng& rng){
		using W=OwnerLogWrite; using R=InventoryCmLookupResult;
		const auto s=pending_; pending_={};
		SecretBuffer<32> selected; std::memcpy(selected.data(),importTag_.data(),32); importTag_.clear();
		if(!s.target.target){ return W::Denied; }
		auto current=[&](){
			return peer.channel==s.peer.channel && peer.generation==s.peer.generation && peer.transport==s.peer.transport &&
				live(peer) && cm_.stillAuthorizedLease(peer,s.session,s.lease,s.grant,now()) &&
				lifecycle_.managerLease(s.peer.channel,now())==s.unlock;
		};
		if(!current() || cm_.lease(peer,s.session,now())!=s.lease || !(coordinator_.physicalTarget(now())==s.target)){
			coordinator_.cancelReservation(s.target); return W::Denied;
		}
		const auto lock=coordinator_.beginWrite(s.target,s.peer.transport,now());
		if(!lock){ coordinator_.cancelReservation(s.target); return W::Denied; }
		auto permit=[&](){ return current() && coordinator_.canContinue(lock,now()); };
		W result=W::Denied;
		const bool ok=lifecycle_.withManagerKeyGuarded(s.peer.channel,now,permit,[&](const SecretBuffer<32>& dek,auto guard){
			RecoveryDeviceId recovery;
			if(!readRecoveryDeviceIdForInventory(recovery,access_,owner_,peer,store_,now,[&](const ManagerHttpPeer&){ return guard(); })){ return false; }
			ManagerPasskeyInfo before{},after{};
			if(!provider_.info(s.grant,before) || !(before==s.info) || !guard()){ return false; }
			SecretBuffer<Capacity> old,next; SecretBuffer<32> key; InventoryMetadataValidator schema(nullptr,true);
			std::size_t n=0,m=0; std::uint32_t revision=0;
			if(!record_.load(old,n,revision,dek,aead,schema,guard)){ result=guard()?W::Failed:W::Denied; return false; }
			if(revision!=s.generation){ result=W::Conflict; return true; }
			if(!deriveInventoryBindingKey(key,dek,vault_)){ return false; }
			if(s.target.kind==ManagerWriteKind::RecheckPasskeyMetadata){
				if(!recovery_inventory_detail::reconcile(next,m,old.data(),n,s.id,key,device_,recovery,provider_,s.grant,before.existing,guard)){ return false; }
			}else{
				bool seen=false,matched=false;
				const bool visited=provider_.withRecord(s.grant,s.index,[&](const ManagerCmRecord& row){
					if(seen){ matched=false; return false; }
					seen=true; SecretBuffer<33> resolved;
					auto lookup=[&](const SecretBuffer<Capacity>& image,std::size_t len){
						return resolveInventoryCmWithRecoveryDevice(resolved,image.data(),len,key,device_,recovery,name_,row);
					};
					const bool adding=s.target.kind==ManagerWriteKind::ImportPasskeyMetadata;
					if(!guard() || lookup(old,n)!=(adding?R::Missing:R::Unassociated)){ return false; }
					const bool generated=adding?
						recovery_inventory_detail::importSelected(next,m,old.data(),n,s.id,key,device_,recovery,name_,row,selected):
						recovery_inventory_detail::associate(next,m,old.data(),n,s.id,recovery);
					matched=generated && lookup(next,m)==R::Match && mbedtls_ct_memcmp(resolved.data(),s.id.data(),32)==0 && guard();
					return matched;
				});
				if(!visited || !matched){ return false; }
			}
			key.clear();
			if(!guard() || !provider_.info(s.grant,after) || !(before==after) || !guard()){ return false; }
			recovery_inventory_detail::Transition validator{old.data(),n,next.data(),m};
			result=record_.replace(s.generation,next,m,dek,aead,rng,validator,guard);
			return result==W::Saved || result==W::Conflict;
		});
		const bool finished=coordinator_.finishWrite(lock);
		return !finished || (!ok && result==W::Saved)?W::Uncertain:result;
	}
};
}
