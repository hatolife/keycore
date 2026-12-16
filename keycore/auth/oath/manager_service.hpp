#pragma once
#include "manager_reservation.hpp"
#include "registry_vault.hpp"
#include "record_output.hpp"
#include "format.hpp"
#include "hid_session.hpp"
#include "key_binding.hpp"
#include "record_hid_output.hpp"
#include "../secret/manager_secret_lifecycle.hpp"
namespace keycore {
// Manager内部サービス。HIDは明示選択の内部経路に限定し、製品のUSB・保護Storeは別途接続する。
// Clockは信頼済み64bit単調ミリ秒時計、Calculateは既存HMAC実装とする。
struct OathManagerReply {
	std::uint64_t id=0,featureLease=0,freshGrant=0; unsigned digits=0; SecretBuffer<8> code; OathCodeWindow window{};
	void clear(){ id=featureLease=freshGrant=0; digits=0; code.clear(); window={}; }
};
// 旧評価用の直接鍵を明示的に維持する。用途限定解除の製品経路には使用しない。
struct OathDirectEvaluationKey {
	static constexpr bool SupportsFeatureUnlock=false;
	bool derive(SecretBuffer<32>& out,const SecretBuffer<32>& root) const{ std::copy_n(root.data(),root.size(),out.data()); return true; }
};
template<std::size_t N,std::size_t Slots,class Store,class Aead,class Rng,class Clock,class Calculate,class Registry=OathRegistryRecords<Slots>,class KeyPolicy=OathDirectEvaluationKey> class OathManagerService {
	ManagerAccess& access_; ManagerOwnerSession& owner_; ManagerWriteCoordinator& coordinator_; ManagerSecretLifecycle& lifecycle_;
	Store& store_; Aead& aead_; Rng& rng_; Clock& clock_; Calculate calculate_; Registry registry_; KeyPolicy keyPolicy_;
	OathManagerReservation<ManagerSecretLifecycle> reservation_;
	OathClock time_; OathRecordOutput output_; OathPhysicalTrigger physical_;
	std::uint64_t preparedAt_=0,preparedHidId_=0,preparedHidUsb_=0,preparedFreshFeature_=0;
	const void* bindingCache_=nullptr;
	std::uint64_t bindingLease_=0,bindingGeneration_=0;
	std::uint32_t bindingAccess_=0;
	ManagerHttpPeer pendingFeaturePeer_{};
	std::uint64_t pendingFeature_=0,pendingFeatureManager_=0,pendingFeatureFido_=0;
	std::uint32_t pendingFeatureOwner_=0,pendingFeatureAt_=0;
	// 追加再認証を要求する物理出力だけに使用する一回限りの許可。秘密鍵やコードは保持しない。
	struct PhysicalFresh { std::uint64_t request=0,id=0,manager=0,feature=0,fido=0,at=0,created=0; ManagerHttpPeer peer{}; std::uint32_t owner=0; bool ready=false; } fresh_;
	void clearFresh(){ fresh_={}; }
	bool freshLive(){
		const auto current=clock_(); const auto n=static_cast<std::uint32_t>(current);
		return fresh_.request && current>=fresh_.at && current-fresh_.at<30000u && (fresh_.ready || (current>=fresh_.created && current-fresh_.created<5000u)) && peer(fresh_.peer) && owner_.sessionId(fresh_.peer.channel,n)==fresh_.owner && lifecycle_.managerLease(fresh_.peer.channel,n)==fresh_.manager && lifecycle_.featureLease(n)==fresh_.feature && coordinator_.fidoGeneration()==fresh_.fido;
	}
	bool freshPending() const{ return fresh_.request && !fresh_.ready; }
	bool pendingFeatureLive(){
		const auto current=now(); return pendingFeature_ && current-pendingFeatureAt_<5000u && peer(pendingFeaturePeer_) && owner_.sessionId(pendingFeaturePeer_.channel,current)==pendingFeatureOwner_ && lifecycle_.managerLease(pendingFeaturePeer_.channel,current)==pendingFeatureManager_ && coordinator_.fidoGeneration()==pendingFeatureFido_ && lifecycle_.featureLease(current)==pendingFeature_;
	}
	void clearPendingFeature(bool lock){
		const auto lease=pendingFeature_; pendingFeature_=pendingFeatureManager_=pendingFeatureFido_=0; pendingFeatureOwner_=pendingFeatureAt_=0; pendingFeaturePeer_={};
		if(lock && lease && lifecycle_.featureLease(now())==lease){ lifecycle_.lockFeature(); invalidateBindings(); }
	}
	void invalidateBindings(){ bindingCache_=nullptr; bindingLease_=bindingGeneration_=0; bindingAccess_=0; physical_.cancel(); }
	bool bindingsLive(std::uint64_t lease) const{ return !Registry::SupportsBindings || (bindingCache_ && lease && bindingLease_==lease && bindingAccess_==access_.generation()); }
	bool bound() const{ return owner_.usesAccess(access_) && coordinator_.usesOwner(access_,owner_) && lifecycle_.usesOwner(access_,owner_); }
	bool peer(const ManagerHttpPeer& p) const{ return bound() && p.usbManagement && p.channel && p.connection && p.transport==ManagerTransport::VerifiedHttps && p.generation==access_.generation() && access_.mode()==ManagerMode::Secure; }
	std::uint32_t now(){ return static_cast<std::uint32_t>(clock_()); }
	void clearHidReservation(){ preparedHidId_=preparedHidUsb_=0; }
	// Managerのルート鍵は借用中だけ使用し、OATH用鍵を全操作に共通のポリシーで供給する。
	template<class Permit,class Use> bool withManagerOathKey(std::uint64_t channel,Permit permit,Use use){
		return lifecycle_.withManagerKeyGuarded(channel,[&](){ return now(); },permit,[&](const SecretBuffer<32>& root,auto guard){
			SecretBuffer<32> dek; return guard() && keyPolicy_.derive(dek,root) && guard() && use(static_cast<const SecretBuffer<32>&>(dek),guard);
		});
	}
	bool hidLive(const OathHidScope& scope,std::uint64_t usb){
		return scope.valid() && scope.origin==OathHidOrigin::Manager && usb==scope.usb && access_.mode()==ManagerMode::Secure && access_.generation()==scope.generation && owner_.sessionId(scope.channel,now())==scope.owner && lifecycle_.managerLease(scope.channel,now())==scope.lease && coordinator_.fidoGeneration()==scope.fido;
	}
	bool physicalLive(const OathHidScope& scope,std::uint64_t usb,std::uint64_t binding,unsigned layer,bool eligible){
		const auto current=clock_(); const auto n=static_cast<std::uint32_t>(current);
		if(scope.freshLease && (current<scope.freshAt || current-scope.freshAt>=30000 || owner_.sessionId(scope.channel,n)!=scope.owner || lifecycle_.managerLease(scope.channel,n)!=scope.freshLease)){ return false; }
		return eligible && bindingsLive(scope.lease) && (!Registry::SupportsBindings || bindingGeneration_==binding) && scope.valid() && scope.origin==OathHidOrigin::Physical && usb==scope.usb && binding==scope.binding && layer==scope.layer && access_.mode()==ManagerMode::Secure && access_.generation()==scope.generation && coordinator_.fidoGeneration()==scope.fido && lifecycle_.featureLease(now())==scope.lease;
	}
public:
	bool usesCoordinator(const ManagerWriteCoordinator& coordinator) const{ return bound() && &coordinator==&coordinator_; }
	using Entries=std::array<OathRegistryEntry,Slots>;
	static constexpr bool SupportsBindings=Registry::SupportsBindings;
	static constexpr bool SupportsFeatureUnlock=SupportsBindings && KeyPolicy::SupportsFeatureUnlock;
	OathManagerService(ManagerAccess& access,ManagerOwnerSession& owner,ManagerWriteCoordinator& coordinator,ManagerSecretLifecycle& lifecycle,Store& store,Aead& aead,Rng& rng,Clock& clock,Calculate calculate,Registry registry=Registry{},KeyPolicy keyPolicy=KeyPolicy{}):access_(access),owner_(owner),coordinator_(coordinator),lifecycle_(lifecycle),store_(store),aead_(aead),rng_(rng),clock_(clock),calculate_(calculate),registry_(registry),keyPolicy_(keyPolicy),reservation_(access,owner,coordinator,lifecycle){}
	OathManagerService(const OathManagerService&)=delete;
	OathManagerService& operator=(const OathManagerService&)=delete;
	void poll(){ const auto current=clock_(); if(!time_.observe(current)){ clearFresh(); } reservation_.poll(static_cast<std::uint32_t>(current)); if(pendingFeature_ && !pendingFeatureLive()){ clearPendingFeature(true); } if(fresh_.request && !freshLive()){ clearFresh(); } if(!bindingsLive(lifecycle_.featureLease(static_cast<std::uint32_t>(current)))){ invalidateBindings(); } }
	void cancel(){ reservation_.cancel(); clearFresh(); preparedFreshFeature_=0; clearHidReservation(); clearPendingFeature(true); invalidateBindings(); }
	// 本体USB世代の失効を共有認証・排他・用途別解除に伝える。HTTPチャネル終了とは区別する。
	void connectionChanged(){ cancel(); coordinator_.invalidate(); lifecycle_.connectionChanged(); }
	void channelClosed(std::uint64_t channel){ reservation_.channelClosed(channel); if(channel && fresh_.peer.channel==channel){ clearFresh(); } if(channel && pendingFeaturePeer_.channel==channel){ clearPendingFeature(true); } }
	// 解除応答の配送完了通知は信頼済み内部経路からだけ受け取る。未配送・期限切れでは鍵を破棄する。
	bool featureUnlockCurrent(std::uint64_t lease){ return lease && lease==pendingFeature_ && pendingFeatureLive(); }
	bool finishFeatureUnlock(std::uint64_t lease,bool delivered){ if(!lease || lease!=pendingFeature_){ return false; } const bool ok=delivered && pendingFeatureLive(); clearPendingFeature(!ok); return ok; }
	// 応答の配送完了まで物理取得を許可しない。未配送・失効時は許可を消去する。
	bool physicalFreshCurrent(std::uint64_t id){ return id && id==fresh_.request && freshPending() && freshLive(); }
	bool finishPhysicalFresh(std::uint64_t id,bool delivered){
		if(!id || id!=fresh_.request || !freshPending()){ return false; }
		const bool ok=delivered && freshLive(); if(!ok){ clearFresh(); return false; }
		fresh_.ready=true; physical_.cancel(); return true;
	}
	// 状態取得と手動ロックは認証済み所有者だけに許可する。Manager鍵の解除は不要とする。
	bool featureStatus(const ManagerHttpPeer& p,std::uint8_t& state){
		state=0; if(!SupportsFeatureUnlock || !peer(p) || !owner_.sessionId(p.channel,now())){ return false; }
		poll(); if(!lifecycle_.featureConfigured()){ return true; }
		state=1; if(!pendingFeature_ && lifecycle_.featureLease(now())){ state=2; } return true;
	}
	bool lockFeatureFor(const ManagerHttpPeer& p){
		if(!SupportsFeatureUnlock || !peer(p) || !owner_.sessionId(p.channel,now())){ return false; }
		cancel(); lifecycle_.lockFeature(); return true;
	}
	void cancelPhysicalInput(){ physical_.cancel(); }
	bool physicalHidAvailable(){ const auto current=clock_(); const auto n=static_cast<std::uint32_t>(current); const auto lease=lifecycle_.featureLease(n); return !pendingFeature_ && !freshPending() && bound() && time_.observe(current) && coordinator_.physicalOtpAvailable(n) && lease && bindingsLive(lease); }
	// 永続割当ありの製品周期で走査前に呼ぶ。同じ長寿命のRAM割当を渡し、変更時は全解放確認後だけ再読込する。
	// eligibleは通常入力・USB・他承認との非競合を表す。確認のみでは鍵の無操作期限を更新しない。
	template<std::size_t Capacity,class Eligible> bool syncPhysicalBindings(OathKeyBindings<Capacity>& bindings,Eligible eligible){
		static_assert(Registry::SupportsBindings,"persistent OATH bindings required");
		const auto current=clock_(); const auto n=static_cast<std::uint32_t>(current); const auto lease=lifecycle_.featureLease(n);
		const bool valid=!pendingFeature_ && bound() && time_.observe(current) && lease;
		if(valid && bindingsLive(lease) && bindingCache_==&bindings && bindingGeneration_==bindings.generation()){ return true; }
		invalidateBindings(); bindings.clear();
		if(!valid || !eligible() || !coordinator_.physicalOtpAvailable(n)){ return false; }
		const auto access=access_.generation(); const auto fido=coordinator_.fidoGeneration();
		if(!fido){ return false; }
		const auto lock=coordinator_.beginRead(now()); if(!lock){ return false; }
		const auto permit=[&](){ return eligible() && access_.mode()==ManagerMode::Secure && access_.generation()==access && coordinator_.fidoGeneration()==fido && lifecycle_.featureLease(now())==lease; };
		std::uint32_t generation=0;
		const bool ok=lifecycle_.withFeatureKeyGuarded(lease,[&](){ return now(); },permit,[&](const SecretBuffer<32>& dek,auto guard){
			OathRegistryVault<N,Slots,Store,Aead,Rng,decltype(guard),Registry> vault(store_,dek,aead_,rng_,guard,registry_);
			return vault.readBindings(bindings,generation);
		});
		const bool finished=coordinator_.finishRead(lock);
		if(!ok || !finished || !generation || !permit()){ bindings.clear(); if(lifecycle_.featureLease(now())==lease){ lifecycle_.lockFeature(); } return false; }
		bindingCache_=&bindings; bindingGeneration_=bindings.generation(); bindingLease_=lease; bindingAccess_=access; return true;
	}
	// 走査開始から確定まで同じ解除・接続・FIDO・割当世代に拘束する。期限を延長しない。
	OathPhysicalContext physicalCaptureContext(std::uint64_t usb,std::uint64_t binding,unsigned layer){
		return {usb,lifecycle_.featureLease(now()),binding,layer,coordinator_.fidoGeneration(),access_.generation()};
	}
	// 通常のHTTP経路ではHIDを予約しない。明示選択の内部経路はprepareHidを使う。
	std::uint64_t prepare(const ManagerHttpPeer& p,const OathManagerRequest& request,const std::uint8_t* data=nullptr,std::size_t size=0){
		const auto current=clock_(); if(pendingFeature_ || freshPending() || (request.kind==ManagerWriteKind::AuthorizePhysicalOtpFresh && (!SupportsFeatureUnlock || !lifecycle_.featureLease(static_cast<std::uint32_t>(current)))) || (request.kind==ManagerWriteKind::UnlockOtpFeature && (!SupportsFeatureUnlock || !lifecycle_.featureConfigured())) || request.kind==ManagerWriteKind::RequestOtpHidFresh || (request.kind==ManagerWriteKind::SetOtpBinding && !Registry::SupportsBindings) || !time_.observe(current)){ return 0; }
		const auto id=reservation_.prepare(p,request,data,size,static_cast<std::uint32_t>(current)); if(id){ clearFresh(); preparedAt_=current; preparedFreshFeature_=request.kind==ManagerWriteKind::AuthorizePhysicalOtpFresh?lifecycle_.featureLease(static_cast<std::uint32_t>(current)):0; clearHidReservation(); } return id;
	}
	// usbは信頼済みキーボードPortの現用接続世代。HTTP本文から取得しない。
	std::uint64_t prepareHid(const ManagerHttpPeer& p,std::uint64_t selected,std::uint64_t usb){
		const auto current=clock_(); if(!usb || !selected || freshPending() || !time_.observe(current)){ return 0; }
		const auto id=reservation_.prepare(p,{ManagerWriteKind::RequestOtpHidFresh,0,selected},nullptr,0,static_cast<std::uint32_t>(current));
		if(id){ clearFresh(); preparedFreshFeature_=0; preparedHidId_=id; preparedHidUsb_=usb; } return id;
	}
	std::uint32_t beginReauth(const ManagerHttpPeer& p,std::uint64_t id){ return reservation_.beginReauth(p,id,now()); }
	bool validFor(const ManagerHttpPeer& p,std::uint64_t id){ return reservation_.validFor(p,id,now()); }
	bool cancelFor(const ManagerHttpPeer& p,std::uint64_t id){ if(!reservation_.cancelFor(p,id,now())){ return false; } if(id==preparedHidId_){ clearHidReservation(); } return true; }
	// TOTPは生成時と同じステップ内だけ配送する。HOTPは外側の配送期限に従う。
	bool codeCurrent(const OathCodeWindow& w){ if(!w.period){ return true; } std::uint64_t counter=0; return time_.readCounter(clock_(),w.period,counter) && counter==w.counter; }
	// 予約済み再認証・物理承認を消費し、既存の共通取得ゲートからHIDへ渡す。成功は配送予約であり転送完了ではない。
	// usbNowは同じ信頼済みPortの接続世代を返す。単一実行文脈で同じSessionを周期処理へ渡す。
	// 失敗でもHOTP保存済みの場合があるため、自動再試行しない。
	template<class Port,class UsbNow> bool commitHid(const ManagerHttpPeer& p,std::uint64_t id,OathHidSession<Port,ManagerWriteCoordinator>& session,UsbNow usbNow){
		if(!id || id!=preparedHidId_ || !session.usesCoordinator(coordinator_) || !reservation_.validFor(p,id,now())){ return false; }
		const auto usb=preparedHidUsb_; clearHidReservation();
		if(session.blocked() || usbNow()!=usb){ reservation_.cancelFor(p,id,now()); return false; }
		OathHidScope scope{OathHidOrigin::Manager,0,usb,lifecycle_.managerLease(p.channel,now()),coordinator_.fidoGeneration(),0,p.channel,p.generation,owner_.sessionId(p.channel,now())};
		bool queued=false;
		const bool ok=reservation_.execute(p,id,[&](){ return now(); },[&](const OathManagerRequest& r,const SecretBuffer<OathRecordBytes>&,auto permit){
			if(r.kind!=ManagerWriteKind::RequestOtpHidFresh){ return false; } scope.id=r.id;
			const auto live=[&](const OathHidScope& s){ return permit() && hidLive(s,usbNow()); };
			if(!live(scope)){ return false; }
			return withManagerOathKey(p.channel,permit,[&](const SecretBuffer<32>& dek,auto guard){
				OathRegistryVault<N,Slots,Store,Aead,Rng,decltype(guard),Registry> vault(store_,dek,aead_,rng_,guard,registry_);
				bool consumed=false;
				const auto grant=[&](std::uint64_t selected,OathOutput mode,OathEvidence& evidence){
					if(consumed || selected!=r.id || mode!=OathOutput::ManagerHid || !guard() || !live(scope)){ return false; }
					consumed=true; evidence={true,true,true,true,false}; return true;
				};
				queued=queueOathHid(output_,time_,vault,session,scope,{true,true},[&](){ return clock_(); },grant,live,calculate_);
				return guard() && live(scope);
			});
		});
		if(!ok || !queued || !hidLive(scope,usbNow()) || !session.seal(now())){
			if(queued){ session.cancel(); } return false;
		}
		if(!hidLive(scope,usbNow())){ session.cancel(); return false; } return true;
	}
	// デバウンス済みの専用ローカル走査だけを渡す。通常アクションと他の物理承認を抑止した状態をeligibleで確認する。
	// このStoreはOATH専用台帳とし、用途限定鍵は同じ台帳のDEKを解除する。一般Manager保存庫の鍵を流用しない。
	// 選択証拠は内部で一度だけ生成・消費し、外部から選択IDや解除世代を注入する入口を設けない。
	template<std::size_t Capacity,class Port,class UsbNow,class LayerNow,class Eligible,class CanAcquire> bool samplePhysicalHid(const OathKeyBindings<Capacity>& bindings,std::uint64_t localPressed,OathHidSession<Port,ManagerWriteCoordinator>& session,UsbNow usbNow,LayerNow layerNow,Eligible eligible,CanAcquire canAcquire){
		const auto current=clock_();
		if(freshPending() || !bound() || !session.usesCoordinator(coordinator_) || session.blocked() || !time_.observe(current) || !eligible() || !coordinator_.physicalOtpAvailable(static_cast<std::uint32_t>(current))){ physical_.cancel(); return false; }
		const OathPhysicalContext context{usbNow(),lifecycle_.featureLease(now()),bindings.generation(),layerNow(),coordinator_.fidoGeneration(),access_.generation()};
		if(!context.fido || !context.generation || !bindingsLive(context.lease) || (Registry::SupportsBindings && (bindingCache_!=&bindings || bindingGeneration_!=context.binding))){ physical_.cancel(); return false; }
		const auto selected=physical_.sample(bindings,context,localPressed,current,true,canAcquire()); if(!selected.id){ return false; }
		OathHidScope scope{OathHidOrigin::Physical,selected.id,context.connection,context.lease,context.fido,context.binding,0,context.generation,0,context.layer};
		if(fresh_.ready && fresh_.id==scope.id && freshLive()){ scope.channel=fresh_.peer.channel; scope.owner=fresh_.owner; scope.freshLease=fresh_.manager; scope.freshAt=fresh_.at; }
		clearFresh();
		const auto permit=[&](){ return physicalLive(scope,usbNow(),bindings.generation(),layerNow(),eligible() && canAcquire()); };
		bool queued=false;
		const bool ok=coordinator_.withPhysicalOtp([&](){ return now(); },permit,[&](auto guard){
			return lifecycle_.withFeatureKeyGuarded(scope.lease,[&](){ return now(); },guard,[&](const SecretBuffer<32>& dek,auto keyGuard){
				OathRegistryVault<N,Slots,Store,Aead,Rng,decltype(keyGuard),Registry> vault(store_,dek,aead_,rng_,keyGuard,registry_);
				if(!vault.requirePhysicalBinding(context.layer,selected.key)){ return false; }
				bool consumed=false;
				const auto grant=[&](std::uint64_t id,OathOutput mode,OathEvidence& evidence){
					if(consumed || id!=scope.id || mode!=OathOutput::PhysicalHid || !keyGuard()){ return false; }
					consumed=true; evidence={true,false,scope.freshLease!=0,true,false}; return true;
				};
				const auto live=[&](const OathHidScope&){ return keyGuard(); };
				queued=queueOathHid(output_,time_,vault,session,scope,{false,true},[&](){ return clock_(); },grant,live,calculate_);
				return keyGuard();
			});
		});
		if(!ok || !queued || !permit() || !session.seal(now())){ if(queued){ session.cancel(); } if(Registry::SupportsBindings){ invalidateBindings(); } return false; }
		if(!permit()){ session.cancel(); if(Registry::SupportsBindings){ invalidateBindings(); } return false; } return true;
	}
	template<std::size_t Capacity,class Port,class UsbNow,class LayerNow,class Eligible> bool samplePhysicalHid(const OathKeyBindings<Capacity>& bindings,std::uint64_t localPressed,OathHidSession<Port,ManagerWriteCoordinator>& session,UsbNow usbNow,LayerNow layerNow,Eligible eligible){
		return samplePhysicalHid(bindings,localPressed,session,usbNow,layerNow,eligible,[](){ return true; });
	}
	// 同じ周期処理で両出力元を配送し、物理キー割当・レイヤー・入力排他・解除世代も毎回確認する。
	template<std::size_t Capacity,class Port,class UsbNow,class LayerNow,class Eligible,class CanPress> OathHidResult tickHid(OathHidSession<Port,ManagerWriteCoordinator>& session,UsbNow usbNow,const OathKeyBindings<Capacity>& bindings,LayerNow layerNow,Eligible eligible,CanPress canPress){
		if(!session.usesCoordinator(coordinator_)){ return OathHidResult::Aborted; }
		const auto current=clock_(); if(!time_.observe(current)){ session.cancel(); }
		return session.tick(current,[&](const OathHidScope& scope){
			if(!eligible()){ return false; }
			if(scope.origin==OathHidOrigin::Physical){ if(Registry::SupportsBindings && bindingCache_!=&bindings){ return false; } return physicalLive(scope,usbNow(),bindings.generation(),layerNow(),true); }
			return hidLive(scope,usbNow());
		},[&](std::uint16_t period,std::uint64_t counter){ return codeCurrent({period,counter}); },canPress);
	}
	template<std::size_t Capacity,class Port,class UsbNow,class LayerNow,class Eligible> OathHidResult tickHid(OathHidSession<Port,ManagerWriteCoordinator>& session,UsbNow usbNow,const OathKeyBindings<Capacity>& bindings,LayerNow layerNow,Eligible eligible){
		return tickHid(session,usbNow,bindings,layerNow,eligible,[](){ return true; });
	}
	template<class Port,class UsbNow> OathHidResult tickHid(OathHidSession<Port,ManagerWriteCoordinator>& session,UsbNow usbNow){
		if(!session.usesCoordinator(coordinator_)){ return OathHidResult::Aborted; }
		const auto current=clock_(); if(!time_.observe(current)){ session.cancel(); }
		return session.tick(current,[&](const OathHidScope& scope){ return hidLive(scope,usbNow()); },[&](std::uint16_t period,std::uint64_t counter){ return codeCurrent({period,counter}); });
	}
	// 一覧はSecure・所有者・解除済み鍵・共有読取り排他に拘束する。シードは返さない。
	bool list(const ManagerHttpPeer& p,Entries& out,std::uint32_t& generation){
		out={}; generation=0;
		if(!peer(p) || !owner_.admit(p.channel,ManagerOperation::ReadOtpMetadata,0,false,now())){ return false; }
		const auto session=owner_.sessionId(p.channel,now()); const auto lease=lifecycle_.managerLease(p.channel,now()); const auto fido=coordinator_.fidoGeneration();
		if(!session || !lease || !fido){ return false; }
		const auto lock=coordinator_.beginRead(now()); if(!lock){ return false; }
		const auto permit=[&](){ return peer(p) && owner_.sessionId(p.channel,now())==session && lifecycle_.managerLease(p.channel,now())==lease && coordinator_.fidoGeneration()==fido; };
		const bool ok=withManagerOathKey(p.channel,permit,[&](const SecretBuffer<32>& dek,auto guard){ OathRegistryVault<N,Slots,Store,Aead,Rng,decltype(guard),Registry> vault(store_,dek,aead_,rng_,guard,registry_); return vault.list(out,generation); });
		const bool finished=coordinator_.finishRead(lock);
		if(!ok || !finished || !permit()){ out={}; generation=0; return false; } return true;
	}
	// 割当一覧は登録一覧と同じSecure・所有者・鍵・共有読取り排他で保護する。
	bool listBindingImage(const ManagerHttpPeer& p,std::uint8_t* out,std::size_t cap,std::size_t& written,std::uint32_t& generation,std::uint64_t& allowed){
		written=0; generation=0; allowed=0;
		if(!SupportsBindings || !peer(p) || !owner_.admit(p.channel,ManagerOperation::ReadOtpMetadata,0,false,now())){ return false; }
		const auto session=owner_.sessionId(p.channel,now()); const auto lease=lifecycle_.managerLease(p.channel,now()); const auto fido=coordinator_.fidoGeneration();
		if(!session || !lease || !fido){ return false; }
		const auto lock=coordinator_.beginRead(now()); if(!lock){ return false; }
		const auto permit=[&](){ return peer(p) && owner_.sessionId(p.channel,now())==session && lifecycle_.managerLease(p.channel,now())==lease && coordinator_.fidoGeneration()==fido; };
		const bool ok=withManagerOathKey(p.channel,permit,[&](const SecretBuffer<32>& dek,auto guard){ OathRegistryVault<N,Slots,Store,Aead,Rng,decltype(guard),Registry> vault(store_,dek,aead_,rng_,guard,registry_); return vault.listBindingImage(out,cap,written,generation,allowed); });
		const bool finished=coordinator_.finishRead(lock);
		if(!ok || !finished || !permit()){ if(out){ std::fill_n(out,written,0); } written=0; generation=0; allowed=0; return false; } return true;
	}
	// 再認証済み予約を消費し、DEKを操作中だけ借用する。結果不明の変更やコード取得は自動再試行しない。
	OwnerLogWrite commit(const ManagerHttpPeer& p,std::uint64_t id,OathManagerReply& reply){
		using W=OwnerLogWrite; reply.clear(); if(id && id==preparedHidId_){ return W::Denied; } OathManagerReply candidate; W result=W::Denied; bool synchronized=false,featureAttempted=false; std::uint64_t freshId=0,freshFeature=0;
		const bool ok=reservation_.execute(p,id,[&](){ return now(); },[&](const OathManagerRequest& r,const SecretBuffer<OathRecordBytes>& record,auto permit){
			if(r.kind==ManagerWriteKind::UnlockOtpFeature){
				if(!SupportsFeatureUnlock || !lifecycle_.featureConfigured()){ return false; }
				featureAttempted=true; invalidateBindings(); lifecycle_.lockFeature(); SecretBuffer<32> candidateKey;
				const bool verified=withManagerOathKey(p.channel,permit,[&](const SecretBuffer<32>& dek,auto guard){
					OathRegistryVault<N,Slots,Store,Aead,Rng,decltype(guard),Registry> vault(store_,dek,aead_,rng_,guard,registry_);
					if(!vault.verify() || !guard()){ return false; }
					std::copy_n(dek.data(),dek.size(),candidateKey.data()); return true;
				});
				if(!verified || !permit()){ result=W::Failed; return false; }
				if(!lifecycle_.unlockFeature(p.channel,[&](){ return now(); },permit,[&](SecretBuffer<32>& out){ std::copy_n(candidateKey.data(),candidateKey.size(),out.data()); return permit(); })){ return false; }
				candidate.featureLease=lifecycle_.featureLease(now()); result=W::Saved; return candidate.featureLease && permit();
			}
			if(r.kind==ManagerWriteKind::SynchronizeOtpTime){
				const auto current=clock_(); if(current<preparedAt_ || current-preparedAt_>=30000 || !permit()){ return false; }
				const auto elapsed=current-preparedAt_; const auto uncertainty=r.uncertaintyMs+(elapsed*OathClock::DriftPpm+999999)/1000000;
				if(uncertainty>OathClock::MaxUncertaintyMs || r.utcMs>UINT64_MAX-elapsed){ result=W::Failed; return false; }
				synchronized=time_.synchronize(current,r.utcMs+elapsed,static_cast<std::uint32_t>(uncertainty),true,true); result=synchronized?W::Saved:W::Failed; return synchronized;
			}
			return withManagerOathKey(p.channel,permit,[&](const SecretBuffer<32>& dek,auto guard){
				OathRegistryVault<N,Slots,Store,Aead,Rng,decltype(guard),Registry> vault(store_,dek,aead_,rng_,guard,registry_);
				switch(r.kind){
				case ManagerWriteKind::RegisterOtp: if(Registry::SupportsBindings){ invalidateBindings(); } result=vault.insert(r.generation,record,candidate.id); break;
				case ManagerWriteKind::DeleteOtp: if(Registry::SupportsBindings){ invalidateBindings(); } result=vault.erase(r.generation,r.id); break;
				case ManagerWriteKind::SetOtpBinding: invalidateBindings(); result=vault.setBinding(r.generation,r.layer,r.key,r.id); break;
				case ManagerWriteKind::AuthorizePhysicalOtpFresh: {
					freshFeature=lifecycle_.featureLease(now());
					const bool valid=freshFeature && freshFeature==preparedFreshFeature_ && vault.withRecord(r.id,[&](const std::uint8_t* data,std::size_t size,std::uint64_t){ OathRecordView v; return viewOathRecord(data,size,v,true) && oathSelected(v.kind) && (v.policy.enabled&4) && (v.policy.fresh&4); });
					if(valid && lifecycle_.featureLease(now())==freshFeature && guard()){ freshId=r.id; result=W::Saved; }else{ result=W::Denied; } break;
				}
				case ManagerWriteKind::ChangeOtpPolicy: if(Registry::SupportsBindings){ invalidateBindings(); } result=vault.changePolicy(r.generation,r.id,r.policy); break;
				case ManagerWriteKind::ReadOtpCodePhysicalFresh:
				case ManagerWriteKind::ReadOtpCodeFresh: {
					const bool approved=r.kind==ManagerWriteKind::ReadOtpCodePhysicalFresh;
					const auto mode=r.copy?OathOutput::Copy:OathOutput::Display; std::uint32_t code=0; OathCodeCleanup cleanup(code); bool consumed=false;
					const auto grant=[&](std::uint64_t selected,OathOutput m,OathEvidence& evidence){ if(consumed || selected!=r.id || m!=mode || !guard()){ return false; } consumed=true; evidence={true,true,true,approved,false}; return true; };
					const auto live=[&](std::uint64_t selected,OathOutput m){ return selected==r.id && m==mode && guard(); };
					if(!output_.get(vault,time_,r.id,mode,{true,approved},clock_(),grant,live,calculate_,code,candidate.digits,&candidate.window) || !codeCurrent(candidate.window) || !formatOathCode(code,candidate.digits,candidate.code.data(),candidate.digits)){ result=W::Failed; return guard(); }
					candidate.id=r.id; result=W::Saved; break;
				}
				default: return false;
				}
				return guard();
			});
		});
		if(!ok){ if(featureAttempted){ lifecycle_.lockFeature(); } if(synchronized){ time_.invalidate(); } if(result==W::Saved){ return W::Uncertain; } return result; }
		if(result==W::Saved && featureAttempted){
			pendingFeature_=candidate.featureLease; pendingFeaturePeer_=p; pendingFeatureAt_=now(); pendingFeatureOwner_=owner_.sessionId(p.channel,pendingFeatureAt_); pendingFeatureManager_=lifecycle_.managerLease(p.channel,pendingFeatureAt_); pendingFeatureFido_=coordinator_.fidoGeneration();
			if(!pendingFeatureOwner_ || !pendingFeatureManager_ || !pendingFeatureFido_ || !pendingFeatureLive()){ clearPendingFeature(true); return W::Denied; }
			reply.featureLease=pendingFeature_;
		}
		if(result==W::Saved && freshId){
			const auto current=clock_(); const auto n=static_cast<std::uint32_t>(current);
			fresh_={id,freshId,lifecycle_.managerLease(p.channel,n),freshFeature,coordinator_.fidoGeneration(),preparedAt_,current,p,owner_.sessionId(p.channel,n),false};
			if(!fresh_.owner || !fresh_.manager || !fresh_.fido || !freshLive()){ clearFresh(); return W::Denied; }
			physical_.cancel(); reply.freshGrant=id;
		}
		if(result==W::Saved){ reply.id=candidate.id; reply.digits=candidate.digits; reply.window=candidate.window; std::copy_n(candidate.code.data(),candidate.code.size(),reply.code.data()); } return result;
	}
};
}
