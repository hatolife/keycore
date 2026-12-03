#pragma once
#include <keycore/config_notice.hpp>
namespace ss44 {
// 承認保存版だけが提供する。Manager側は共有の保護設定サービスから変更する。
keycore::ConfigNoticeSettings& configNoticeSettings();
}
