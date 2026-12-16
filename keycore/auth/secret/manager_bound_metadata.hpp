#pragma once
#include "manager_inventory_association.hpp"
namespace keycore {
// CMで確認した経路だけに登録する。一般の台帳サービスとは異なり直前の読取りが必要。
// 対象ID・保存世代・文字列以外の編集入力は受けず、個体IDは専用Storeから読む。
template<std::size_t Capacity,class Record,class Provider,class DeviceStore,class Live> class ManagerBoundMetadata {
	using Id=recovery_inventory_detail::Id;
	ManagerAccess& access_; ManagerOwnerSession& owner_; ManagerWriteCoordinator& coordinator_;
	ManagerSecretLifecycle& lifecycle_; ManagerCmSession<Provider>& cm_; Provider& provider_;
	Record& record_; DeviceStore& store_; Live& live_;
	const std::array<std::uint8_t,16> vault_;
	const std::array<std::uint8_t,32> device_;
	const ManagerPasskeyText name_;
	struct View {
		ManagerHttpPeer peer; ManagerPasskeyInfo catalog;
		std::uint32_t generation,session;
		std::uint64_t lease,grant,unlock;
	};
	View last_{};
	bool editable_=false;
	bool sameContext() const{
		return owner_.usesAccess(access_) && coordinator_.usesOwner(access_,owner_) && lifecycle_.usesOwner(access_,owner_) &&
			cm_.usesContext(access_,owner_,coordinator_,provider_);
	}
	bool current(const View& v,ManagerHttpPeer p,std::uint32_t now){
		return p.connection && p.channel==v.peer.channel && p.generation==v.peer.generation &&
			v.unlock && v.lease && live_(p) && cm_.stillAuthorizedLease(p,v.session,v.lease,v.grant,now) &&
			lifecycle_.managerLease(p.channel,now)==v.unlock;
	}
	// 個体対応表の非公開を維持する。GUI形式v3は表示専用の射影とし、保存には使用しない。
	static bool project(SecretBuffer<Capacity>& out,std::size_t& size,const SecretBuffer<Capacity>& src,std::size_t n){
		using namespace inventory_schema_detail;
		Document d(src.data(),n);
		if(!d.read() || !schema(d,true)){ return false; }
		const auto inv=d.get(1,"inventory"),items=d.get(inv,"items"),links=d.get(inv,"replacements");
		if(d.type(d.get(inv,"version"))!='4'){
			size=d.length(inv); std::memcpy(out.data(),d.data(inv),size); return true;
		}
		const char head[]="{\"version\":3,\"items\":",mid[]=",\"replacements\":";
		const auto bytes=sizeof(head)-1+d.length(items)+sizeof(mid)-1+d.length(links)+1;
		if(bytes>Capacity){ return false; }
		auto q=out.data();
		auto copy=[&](const void* p,std::size_t len){ std::memcpy(q,p,len); q+=len; };
		copy(head,sizeof(head)-1); copy(d.data(items),d.length(items)); copy(mid,sizeof(mid)-1);
		copy(d.data(links),d.length(links)); *q='}'; size=bytes; return true;
	}
	template<class Guard> bool verify(const View& v,const Id& id,const SecretBuffer<Capacity>& image,std::size_t n,
		const RecoveryDeviceId& local,const SecretBuffer<32>& dek,Guard guard){
		using R=InventoryCmLookupResult;
		SecretBuffer<32> key; ManagerPasskeyInfo check{};
		if(!guard() || !provider_.info(v.grant,check) || !(check==v.catalog) || !guard() ||
			!deriveInventoryBindingKey(key,dek,vault_)){ return false; }
		// 表示文字列や行番号だけで対象を推測しない。同一資格情報の重複、再列挙の変化は拒否。
		bool found=false;
		for(std::uint32_t i=0;i<check.existing;++i){
			if(!guard()){ return false; }
			bool seen=false,valid=false;
			const bool complete=provider_.withRecord(v.grant,i,[&](const ManagerCmRecord& row){
				valid=false;
				if(seen || !guard()){ return false; }
				seen=true; SecretBuffer<33> resolved;
				const auto result=resolveInventoryCmWithRecoveryDevice(resolved,image.data(),n,key,device_,local,name_,row);
				if(result==R::Invalid){ return false; }
				if(result==R::Match && mbedtls_ct_memcmp(resolved.data(),id.data(),32)==0){
					if(found){ return false; }
					found=true;
				}
				valid=guard(); return valid;
			});
			if(!complete || !seen || !valid || !guard()){ return false; }
		}
		key.clear();
		return found && provider_.info(v.grant,check) && check==v.catalog && guard();
	}
public:
	ManagerBoundMetadata(ManagerAccess& access,ManagerOwnerSession& owner,ManagerWriteCoordinator& coordinator,
		ManagerSecretLifecycle& lifecycle,ManagerCmSession<Provider>& cm,Provider& provider,Record& record,DeviceStore& store,
		Live& live,const std::array<std::uint8_t,16>& vault,const std::array<std::uint8_t,32>& device,const ManagerPasskeyText& name):
		access_(access),owner_(owner),coordinator_(coordinator),lifecycle_(lifecycle),cm_(cm),provider_(provider),
		record_(record),store_(store),live_(live),vault_(vault),device_(device),name_(name){}
	ManagerBoundMetadata(const ManagerBoundMetadata&)=delete;
	ManagerBoundMetadata& operator=(const ManagerBoundMetadata&)=delete;
	bool viewCurrent(ManagerHttpPeer peer,std::uint32_t generation,std::uint32_t now){
		return generation && generation==last_.generation && peer.usbManagement && peer.transport==ManagerTransport::VerifiedHttps &&
			sameContext() && current(last_,peer,now);
	}
	template<class Service> bool consumeSelection(Service& service,const ManagerWriteTarget& target,ManagerHttpPeer peer,std::uint32_t generation,std::uint32_t now){
		const bool ready=editable_; editable_=false;
		return ready && viewCurrent(peer,generation,now) && service.reserved(target,now) &&
			service.matchesView(last_,target,lifecycle_,cm_,record_,store_,vault_,device_,name_);
	}
	bool permitResponse(ManagerHttpPeer p,std::uint32_t now){
		return p.connection==last_.peer.connection && current(last_,p,now);
	}
	template<class Clock,class Aead> bool readInventory(ManagerHttpPeer p,SecretBuffer<Capacity>& out,std::size_t& size,
		std::uint32_t& generation,Clock now,Aead& aead){
		last_={}; editable_=false; out.clear(); size=0; generation=0;
		if(!sameContext() || !p.connection || !p.usbManagement || p.transport!=ManagerTransport::VerifiedHttps ||
			p.generation!=access_.generation() || access_.mode()!=ManagerMode::Secure || !live_(p) || !owner_.admit(p.channel,ManagerOperation::ReadPasskeys,0,false,now())){ return false; }
		View v{}; v.peer=p; v.session=owner_.sessionId(p.channel,now());
		v.lease=cm_.lease(p,v.session,now()); v.grant=cm_.grantFor(v.session,now()); v.unlock=lifecycle_.managerLease(p.channel,now());
		auto permit=[&](){ return current(v,p,now()); };
		if(!permit()){ return false; }
		const auto lock=coordinator_.beginRead(now()); if(!lock){ return false; }
		const bool ok=lifecycle_.withManagerKeyGuarded(p.channel,now,permit,[&](const SecretBuffer<32>& key,auto guard){
			SecretBuffer<Capacity> src; std::size_t n=0; InventoryMetadataValidator schema(nullptr,true);
			if(!provider_.info(v.grant,v.catalog) || !v.catalog.revision || v.catalog.existing>1024 || !guard()){ return false; }
			return record_.load(src,n,v.generation,key,aead,schema,guard) && guard() && project(out,size,src,n) && guard();
		});
		const bool finished=coordinator_.finishRead(lock);
		if(!ok || !finished || !permit()){ out.clear(); size=0; return false; }
		generation=v.generation; last_=v; editable_=true; return true;
	}
	template<class Clock,class Aead,class Rng> OwnerLogWrite editMetadata(ManagerHttpPeer p,std::uint32_t expected,const Id& id,
		const std::uint8_t* comment,std::size_t cn,const std::uint8_t* label,std::size_t ln,Clock now,Aead& aead,Rng& rng){
		using W=OwnerLogWrite;
		const View v=last_; const bool wasEditable=editable_; editable_=false; last_={};
		if(!wasEditable || !sameContext() || !current(v,p,now()) || !recovery_inventory_detail::validId(id) ||
			!inventory_schema_detail::text(comment,cn,512,false,false) || !inventory_schema_detail::text(label,ln,128,false,false)){ return W::Denied; }
		if(!expected || expected!=v.generation){ return W::Conflict; }
		ManagerWriteTarget target{};
		if(!coordinator_.reserveNew(ManagerWriteKind::EditPasskeyMetadata,p.channel,p.transport,now(),target)){ return W::Denied; }
		const auto lock=coordinator_.beginWrite(target,p.transport,now()); if(!lock){ coordinator_.cancelReservation(target); return W::Denied; }
		auto permit=[&](){ return current(v,p,now()) && coordinator_.canContinue(lock,now()); };
		W result=W::Denied;
		const bool ok=lifecycle_.withManagerKeyGuarded(p.channel,now,permit,[&](const SecretBuffer<32>& key,auto guard){
			RecoveryDeviceId local; InventoryMetadataValidator schema(id.data(),true);
			SecretBuffer<Capacity> src,next; std::size_t n=0,m=0; std::uint32_t revision=0;
			if(!readRecoveryDeviceIdForInventory(local,access_,owner_,p,store_,now,[&](ManagerHttpPeer){ return guard(); })){ return false; }
			if(!record_.load(src,n,revision,key,aead,schema,guard)){ result=guard()?W::Failed:W::Denied; return false; }
			if(revision!=expected){ result=W::Conflict; return true; }
			if(!verify(v,id,src,n,local,key,guard)){ return false; }
			if(!schema.plan(next,m,src.data(),n,comment,cn,label,ln)){ result=W::Failed; return false; }
			src.clear();
			result=record_.replace(expected,next,m,key,aead,rng,schema,guard);
			return result==W::Saved || result==W::Conflict;
		});
		const bool finished=coordinator_.finishWrite(lock);
		if(!finished || (result==W::Saved && (!ok || !current(v,p,now())))){ return W::Uncertain; }
		if(result==W::Saved){ last_=v; last_.peer=p; }
		return result;
	}
};
}
