#pragma once
#include <cstdint>
namespace keycore {
// 登録済みクライアントの個別取得権限。鍵照合済みの内部経路のみで生成する。
enum class ManagerClientResource : std::uint8_t { OtpCode=1, Password=2 };
struct ManagerClientScope {
	std::uint64_t client=0, record=0;
	std::uint32_t registration=0;
	ManagerClientResource resource=ManagerClientResource::OtpCode;
	bool valid() const{ return client && record && registration && (resource==ManagerClientResource::OtpCode || resource==ManagerClientResource::Password); }
};
// 世代と接続を照合する単一要求の内部証拠。通信・鍵・保存庫の解除は別の境界で検証する。
struct ManagerClientRequest {
	ManagerClientScope scope{};
	std::uint64_t channel=0;
	std::uint32_t access=0;
};
// 現在の登録情報と認証済み要求が同じ対象に限定されている場合だけ許可する。
inline bool managerClientScopeAllows(const ManagerClientScope& registered,const ManagerClientRequest& request,std::uint64_t liveChannel,std::uint32_t liveAccess){
	const auto& scope=request.scope;
	return registered.valid() && scope.valid() && liveChannel && liveAccess && request.channel==liveChannel && request.access==liveAccess && registered.client==scope.client && registered.registration==scope.registration && registered.resource==scope.resource && registered.record==scope.record;
}
}
