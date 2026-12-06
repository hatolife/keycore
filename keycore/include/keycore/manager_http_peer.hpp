#pragma once
#include <keycore/manager_access.hpp>
namespace keycore {
// 検証済みの通信層が作成する論理チャネル情報。認証成功の証拠ではない。
struct ManagerHttpPeer {
	std::uint64_t channel=0;
	std::uint32_t generation=0;
	ManagerTransport transport=ManagerTransport::Http;
	bool usbManagement=false;
	std::uint64_t connection=0; // 通信層が発行する単一TCP要求の番号。認証・論理チャネルの代用ではない。
};
}
