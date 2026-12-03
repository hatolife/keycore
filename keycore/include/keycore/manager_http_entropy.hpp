#pragma once
#include <keycore/manager_access.hpp>
#include <keycore/manager_http.hpp>
namespace keycore {
enum class ManagerEntropyResult : std::uint8_t { Ok, Invalid, Denied, Unavailable, Unsupported };
// ManagerHttpSlotの検証済み要求と信頼済みUSB/TLS証拠だけを受け付ける。
// 受信枠の消去と同一実行文脈での呼出しはディスパッチャーの責務とする。
template<class Sink> ManagerEntropyResult managerHttpEntropy(const ManagerHttpRequest& request,const ManagerAccess& access,const ManagerEvidence& evidence,bool usbManagement,std::uint64_t channel,Sink sink){
	using R=ManagerEntropyResult;
	if(!request.post || !request.path.equals("/api/v1/entropy-supplement")){ return R::Unsupported; }
	if(!usbManagement || !channel || !access.admit(ManagerOperation::SupplementEntropy,evidence)){ return R::Denied; }
	if(!request.body.data || request.body.size!=64){ return R::Invalid; }
	// 入力の保証エントロピーは0。応答に乱数や内部状態を含めない。
	if(!sink(reinterpret_cast<const std::uint8_t*>(request.body.data),request.body.size)){ return R::Unavailable; }
	return R::Ok;
}
}
