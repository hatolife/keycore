#pragma once
#include <keycore/config_approval_settings.hpp>
namespace ss44 {
// 承認保存版の内部サービス専用。Secure通信と共有排他が接続されるまで変更不可。
keycore::ConfigApprovalSettings& configApprovalSettings();
}
