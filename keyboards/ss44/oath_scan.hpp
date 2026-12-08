#pragma once
#include "board.hpp"
#include "local_physical.hpp"
#include <key_binding.hpp>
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
	bool armed_=false;
public:
	template<class Master,class Service,class Bindings,class Session> void beforeScan(Master& master,Service& service,const Bindings& bindings,const Session& session,std::uint32_t now,std::uint32_t reserved,bool eligible){
		const auto layer=master.oathLayer(); const auto generation=bindings.generation();
		std::uint32_t mask=0;
		if(eligible && !session.blocked() && master.oathLogicalIdle() && service.physicalHidAvailable()){ mask=oathCaptureMask(bindings,layer,reserved); }
		if(!mask || mask!=mask_ || layer!=layer_ || generation!=binding_){ service.cancelPhysicalInput(); observed_=0; }
		mask_=mask; layer_=layer; binding_=generation; scan_=now;
		armed_=master.requestOathCapture(mask_);
		if(!armed_){ service.cancelPhysicalInput(); observed_=0; }
	}
	// eligibleは認証処理・設定承認・USB・右側入力等の現用状態を、remoteReleasedは右側の生入力解放を返す。
	// clockは本体単調時計。取得中の許可検査でUSBタスクや走査を再入させない。
	template<class Master,class Service,class Bindings,class Session,class Clock,class UsbNow,class Eligible,class RemoteReleased> bool afterScan(Master& master,Service& service,const Bindings& bindings,Session& session,Clock clock,UsbNow usbNow,Eligible eligible,RemoteReleased remoteReleased){
		const bool armed=armed_; armed_=false; LocalPhysicalSample sample;
		const auto now=clock();
		const auto live=[&](){ return eligible() && remoteReleased() && master.oathLogicalIdle() && master.oathCaptureActive(mask_) && master.oathLayer()==layer_ && bindings.generation()==binding_; };
		if(!armed || !live() || !master.takeOathPhysical(now,sample) || sample.now!=scan_){ service.cancelPhysicalInput(); observed_=0; return false; }
		const auto pressed=sample.raw|sample.stable;
		if((pressed&~mask_) || (pressed&(pressed-1u)) || (pressed && observed_ && pressed!=observed_)){ service.cancelPhysicalInput(); observed_=0; return false; }
		if(pressed){ observed_=pressed; }
		// デバウンス前の押下や解放中の再押下では安定状態を全解放として渡さない。
		if(!sample.stable && pressed){ return false; }
		if(!pressed && !master.inputsReleased(now,remoteReleased())){ return false; }
		if(!pressed){ observed_=0; }
		return service.samplePhysicalHid(bindings,sample.stable,session,usbNow,[&](){ return master.oathLayer(); },live);
	}
	// 実走査後、通常HID送信前に呼ぶ。配送・全解放の完了までは通常送信を待たせる。
	template<class Master,class Service,class Bindings,class Session,class Clock,class UsbNow,class Eligible,class RemoteReleased> bool allowNormalReport(Master& master,Service& service,const Bindings& bindings,Session& session,Clock clock,UsbNow usbNow,Eligible eligible,RemoteReleased remoteReleased){
		const auto live=[&](){ return eligible() && master.inputsReleased(clock(),remoteReleased()); };
		service.tickHid(session,usbNow,bindings,[&](){ return master.oathLayer(); },live);
		return !session.blocked();
	}
};
}
