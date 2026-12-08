#pragma once
#include "manager_reservation.hpp"
#include "registry_vault.hpp"
#include "record_output.hpp"
#include "format.hpp"
#include "hid_session.hpp"
#include "record_hid_output.hpp"
#include "../secret/manager_secret_lifecycle.hpp"
namespace keycore {
// Manager内部サービス。HIDは明示選択の内部経路に限定し、製品のUSB・保護Storeは別途接続する。
// Clockは信頼済み64bit単調ミリ秒時計、Calculateは既存HMAC実装とする。
struct OathManagerReply {
	std::uint64_t id=0; unsigned digits=0; SecretBuffer<8> code; OathCodeWindow window{};
	void clear(){ id=0; digits=0; code.clear(); window={}; }
};
template<std::size_t N,std::size_t Slots,class Store,class Aead,class Rng,class Clock,class Calculate> class OathManagerService {
	ManagerAccess& access_; ManagerOwnerSession& owner_; ManagerWriteCoordinator& coordinator_; ManagerSecretLifecycle& lifecycle_;
	Store& store_; Aead& aead_; Rng& rng_; Clock& clock_; Calculate calculate_;
	OathManagerReservation<ManagerSecretLifecycle> reservation_;
	OathClock time_; OathRecordOutput output_;
	std::uint64_t preparedAt_=0,preparedHidId_=0,preparedHidUsb_=0;
	bool peer(const ManagerHttpPeer& p) const{ return coordinator_.usesAccess(access_) && p.usbManagement && p.channel && p.connection && p.transport==ManagerTransport::VerifiedHttps && p.generation==access_.generation() && access_.mode()==ManagerMode::Secure; }
	std::uint32_t now(){ return static_cast<std::uint32_t>(clock_()); }
	void clearHidReservation(){ preparedHidId_=preparedHidUsb_=0; }
	bool hidLive(const OathHidScope& scope,std::uint64_t usb){
		return scope.valid() && scope.origin==OathHidOrigin::Manager && usb==scope.usb && access_.mode()==ManagerMode::Secure && access_.generation()==scope.generation && owner_.sessionId(scope.channel,now())==scope.owner && lifecycle_.managerLease(scope.channel,now())==scope.lease && coordinator_.fidoGeneration()==scope.fido;
	}
public:
	using Entries=std::array<OathRegistryEntry,Slots>;
	OathManagerService(ManagerAccess& access,ManagerOwnerSession& owner,ManagerWriteCoordinator& coordinator,ManagerSecretLifecycle& lifecycle,Store& store,Aead& aead,Rng& rng,Clock& clock,Calculate calculate):access_(access),owner_(owner),coordinator_(coordinator),lifecycle_(lifecycle),store_(store),aead_(aead),rng_(rng),clock_(clock),calculate_(calculate),reservation_(access,owner,coordinator,lifecycle){}
	OathManagerService(const OathManagerService&)=delete;
	OathManagerService& operator=(const OathManagerService&)=delete;
	void poll(){ const auto current=clock_(); time_.observe(current); reservation_.poll(static_cast<std::uint32_t>(current)); }
	void cancel(){ reservation_.cancel(); clearHidReservation(); }
	void channelClosed(std::uint64_t channel){ reservation_.channelClosed(channel); }
	// 通常のHTTP経路ではHIDを予約しない。明示選択の内部経路はprepareHidを使う。
	std::uint64_t prepare(const ManagerHttpPeer& p,const OathManagerRequest& request,const std::uint8_t* data=nullptr,std::size_t size=0){
		const auto current=clock_(); if(request.kind==ManagerWriteKind::RequestOtpHidFresh || !time_.observe(current)){ return 0; }
		const auto id=reservation_.prepare(p,request,data,size,static_cast<std::uint32_t>(current)); if(id){ preparedAt_=current; clearHidReservation(); } return id;
	}
	// usbは信頼済みキーボードPortの現用接続世代。HTTP本文から取得しない。
	std::uint64_t prepareHid(const ManagerHttpPeer& p,std::uint64_t selected,std::uint64_t usb){
		const auto current=clock_(); if(!usb || !selected || !time_.observe(current)){ return 0; }
		const auto id=reservation_.prepare(p,{ManagerWriteKind::RequestOtpHidFresh,0,selected},nullptr,0,static_cast<std::uint32_t>(current));
		if(id){ preparedHidId_=id; preparedHidUsb_=usb; } return id;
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
			return lifecycle_.withManagerKeyGuarded(p.channel,[&](){ return now(); },permit,[&](const SecretBuffer<32>& dek,auto guard){
				OathRegistryVault<N,Slots,Store,Aead,Rng,decltype(guard)> vault(store_,dek,aead_,rng_,guard);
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
		const bool ok=lifecycle_.withManagerKeyGuarded(p.channel,[&](){ return now(); },permit,[&](const SecretBuffer<32>& dek,auto guard){ OathRegistryVault<N,Slots,Store,Aead,Rng,decltype(guard)> vault(store_,dek,aead_,rng_,guard); return vault.list(out,generation); });
		const bool finished=coordinator_.finishRead(lock);
		if(!ok || !finished || !permit()){ out={}; generation=0; return false; } return true;
	}
	// 再認証済み予約を消費し、DEKを操作中だけ借用する。結果不明の変更やコード取得は自動再試行しない。
	OwnerLogWrite commit(const ManagerHttpPeer& p,std::uint64_t id,OathManagerReply& reply){
		using W=OwnerLogWrite; reply.clear(); if(id && id==preparedHidId_){ return W::Denied; } OathManagerReply candidate; W result=W::Denied; bool synchronized=false;
		const bool ok=reservation_.execute(p,id,[&](){ return now(); },[&](const OathManagerRequest& r,const SecretBuffer<OathRecordBytes>& record,auto permit){
			if(r.kind==ManagerWriteKind::SynchronizeOtpTime){
				const auto current=clock_(); if(current<preparedAt_ || current-preparedAt_>=30000 || !permit()){ return false; }
				const auto elapsed=current-preparedAt_; const auto uncertainty=r.uncertaintyMs+(elapsed*OathClock::DriftPpm+999999)/1000000;
				if(uncertainty>OathClock::MaxUncertaintyMs || r.utcMs>UINT64_MAX-elapsed){ result=W::Failed; return false; }
				synchronized=time_.synchronize(current,r.utcMs+elapsed,static_cast<std::uint32_t>(uncertainty),true,true); result=synchronized?W::Saved:W::Failed; return synchronized;
			}
			return lifecycle_.withManagerKeyGuarded(p.channel,[&](){ return now(); },permit,[&](const SecretBuffer<32>& dek,auto guard){
				OathRegistryVault<N,Slots,Store,Aead,Rng,decltype(guard)> vault(store_,dek,aead_,rng_,guard);
				switch(r.kind){
				case ManagerWriteKind::RegisterOtp: result=vault.insert(r.generation,record,candidate.id); break;
				case ManagerWriteKind::DeleteOtp: result=vault.erase(r.generation,r.id); break;
				case ManagerWriteKind::ReadOtpCodeFresh: {
					const auto mode=r.copy?OathOutput::Copy:OathOutput::Display; std::uint32_t code=0; OathCodeCleanup cleanup(code); bool consumed=false;
					const auto grant=[&](std::uint64_t selected,OathOutput m,OathEvidence& evidence){ if(consumed || selected!=r.id || m!=mode || !guard()){ return false; } consumed=true; evidence={true,true,true,false,false}; return true; };
					const auto live=[&](std::uint64_t selected,OathOutput m){ return selected==r.id && m==mode && guard(); };
					if(!output_.get(vault,time_,r.id,mode,{true,false},clock_(),grant,live,calculate_,code,candidate.digits,&candidate.window) || !codeCurrent(candidate.window) || !formatOathCode(code,candidate.digits,candidate.code.data(),candidate.digits)){ result=W::Failed; return guard(); }
					candidate.id=r.id; result=W::Saved; break;
				}
				default: return false;
				}
				return guard();
			});
		});
		if(!ok){ if(synchronized){ time_.invalidate(); } if(result==W::Saved){ return W::Uncertain; } return result; }
		if(result==W::Saved){ reply.id=candidate.id; reply.digits=candidate.digits; reply.window=candidate.window; std::copy_n(candidate.code.data(),candidate.code.size(),reply.code.data()); } return result;
	}
};
}
