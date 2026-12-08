#pragma once
#include "board.hpp"
#include "local_physical.hpp"
#include <key_binding.hpp>
#include <keycore/split_release_state.hpp>
namespace ss44 {
// 現用レイヤーの左側専用割当だけを捕捉する。承認キーとの重複があればそのレイヤー全体を拒否する。
template<std::size_t N> std::uint32_t oathCaptureMask(const keycore::OathKeyBindings<N>& bindings,unsigned layer,std::uint32_t reserved){
	if(layer>=Layers){ return 0; }
	std::uint32_t mask=0;
	for(unsigned key=0;key<64;++key){
		if(!bindings.lookup(layer,key)){ continue; }
		if(key>=KeysPerSide){ return 0; }
		mask|=std::uint32_t{1}<<key;
	}
	if(mask&(reserved|ConfigEntryKeys|ConfigApprovalKeys)){ return 0; } return mask;
}
// 捕捉された実走査を単回消費する。生入力の競合も拒否し、全解放の安定確認まで選択を確定しない。
class OathScan {
	std::uint32_t mask_=0,scan_=0,observed_=0;
	std::uint64_t binding_=0;
	unsigned layer_=0;
	bool armed_=false,waitingRelease_=false;
	using RemoteState=keycore::SplitReleaseState;
	static RemoteState state(RemoteState s){ return s; }
	static RemoteState state(bool released){ if(released){ return RemoteState::Released; } return RemoteState::Unavailable; }
	template<class Service> void cancel(Service& service){ service.cancelPhysicalInput(); observed_=0; waitingRelease_=false; }
public:
	template<class Master,class Service,class Bindings,class Session> void beforeScan(Master& master,Service& service,const Bindings& bindings,const Session& session,std::uint32_t now,std::uint32_t reserved,bool eligible){
		const auto layer=master.oathLayer(); const auto generation=bindings.generation();
		std::uint32_t mask=0;
		if(eligible && !session.blocked() && master.oathLogicalIdle() && service.physicalHidAvailable()){ mask=oathCaptureMask(bindings,layer,reserved); }
		if(!mask || mask!=mask_ || layer!=layer_ || generation!=binding_){ cancel(service); }
		mask_=mask; layer_=layer; binding_=generation; scan_=now;
		armed_=master.requestOathCapture(mask_);
		if(!armed_){ cancel(service); }
	}
	// eligibleは認証処理・設定承認・USB等の現用状態を、remoteReleasedは右側の生入力解放状態を返す。
	// clockは本体単調時計。取得中の許可検査でUSBタスクや走査を再入させない。
	template<class Master,class Service,class Bindings,class Session,class Clock,class UsbNow,class Eligible,class RemoteReleased> bool afterScan(Master& master,Service& service,const Bindings& bindings,Session& session,Clock clock,UsbNow usbNow,Eligible eligible,RemoteReleased remoteReleased){
		const bool armed=armed_; armed_=false; LocalPhysicalSample sample;
		const auto now=clock();
		const auto live=[&](){ return eligible() && state(remoteReleased())!=RemoteState::Unavailable && master.oathLogicalIdle() && master.oathCaptureActive(mask_) && master.oathLayer()==layer_ && bindings.generation()==binding_; };
		if(!armed || !live() || !master.takeOathPhysical(now,sample) || sample.now!=scan_){ cancel(service); return false; }
		const auto pressed=sample.raw|sample.stable;
		if((pressed&~mask_) || (pressed&(pressed-1u)) || (pressed && (waitingRelease_ || (observed_ && pressed!=observed_)))){ cancel(service); return false; }
		if(pressed){ observed_=pressed; }
		// デバウンス前の押下や解放中の再押下では安定状態を全解放として渡さない。
		if(!sample.stable && pressed){ return false; }
		const auto ready=[&](){ return state(remoteReleased())==RemoteState::Released && master.inputsReleased(clock(),true); };
		if(!pressed){
			if(!observed_ && !waitingRelease_ && !master.inputsReleased(now,true)){ return false; }
			waitingRelease_=waitingRelease_ || observed_!=0; observed_=0;
			if(ready()){ waitingRelease_=false; }
		}
		return service.samplePhysicalHid(bindings,sample.stable,session,usbNow,[&](){ return master.oathLayer(); },live,ready);
	}
	// 実走査後、通常HID送信前に呼ぶ。配送・全解放の完了までは通常送信を待たせる。
	template<class Master,class Service,class Bindings,class Session,class Clock,class UsbNow,class Eligible,class RemoteReleased> bool allowNormalReport(Master& master,Service& service,const Bindings& bindings,Session& session,Clock clock,UsbNow usbNow,Eligible eligible,RemoteReleased remoteReleased){
		const auto live=[&](){ return eligible() && state(remoteReleased())!=RemoteState::Unavailable && master.inputsReleased(clock(),true); };
		const auto ready=[&](){ return state(remoteReleased())==RemoteState::Released; };
		service.tickHid(session,usbNow,bindings,[&](){ return master.oathLayer(); },live,ready);
		return !session.blocked();
	}
};
}
