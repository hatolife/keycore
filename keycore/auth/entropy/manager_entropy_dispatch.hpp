#pragma once
#include <keycore/manager_http_entropy.hpp>
#include <keycore/manager_http_slot.hpp>
#include "rng_service.h"
namespace keycore {
// USB/TLS層の検証済み接続から同一実行文脈で呼ぶ。受信枠を取得してから必ず破棄する。
template<std::size_t Capacity> ManagerEntropyResult dispatchManagerEntropy(ManagerHttpSlot<Capacity>& slot,const ManagerAccess& access,const ManagerEvidence& evidence,bool usbManagement,std::uint64_t channel,std::uint32_t now){
	using R=ManagerEntropyResult;
	if(!usbManagement || !channel || !evidence.generation || evidence.generation!=access.generation()){ return R::Denied; }
	ManagerHttpRequest request{};
	if(!slot.take(channel,evidence.generation,now,request)){ return R::Denied; }
	struct Release { ManagerHttpSlot<Capacity>& slot; std::uint64_t channel; ~Release(){ slot.finish(channel); } } release{slot,channel};
	return managerHttpEntropy(request,access,evidence,usbManagement,channel,[](const std::uint8_t* data,std::size_t size){ return keycore_rng_supplement(data,size)==0; });
}
}
