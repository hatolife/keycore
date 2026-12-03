#pragma once
#include "board.hpp"
#include <keycore/config_gesture.hpp>
#include <keycore/config_approval_settings.hpp>
namespace ss44 {
// フォーク側のボード定義で変更する。ホストから書き換えない。
constexpr keycore::ConfigGestureSpec ConfigEntryGesture{keycore::ConfigGestureKind::ChordHold,ConfigEntryKeys,3000u,150u};
// 0はマトリクス、1は専用GP8、2は専用BOOTSEL。後者のbit0は物理キーIDではない。
#ifndef SS44_CONFIG_APPROVAL_SOURCE
#define SS44_CONFIG_APPROVAL_SOURCE 0
#endif
#ifndef SS44_CONFIG_APPROVAL_STYLE
#define SS44_CONFIG_APPROVAL_STYLE 0
#endif
constexpr unsigned ConfigApprovalSource=SS44_CONFIG_APPROVAL_SOURCE;
constexpr auto ConfigInitialStyle=static_cast<keycore::ConfigApprovalStyle>(SS44_CONFIG_APPROVAL_STYLE);
static_assert(SS44_CONFIG_APPROVAL_STYLE<=2 && (ConfigInitialStyle!=keycore::ConfigApprovalStyle::Held || ConfigApprovalSource==1),"held approval requires dedicated GP8");
static_assert(ConfigApprovalSource<=2,"invalid SS44 approval source");
constexpr bool ConfigExternalApproval=ConfigApprovalSource!=0;
constexpr std::uint32_t ConfigSourceKeys=ConfigExternalApproval?1u:ConfigAllowedKeys;
constexpr std::uint32_t ConfigSourceGap=ConfigApprovalSource==2?25u:5u;
constexpr keycore::ConfigGestureSpec ConfigApprovalGesture=ConfigExternalApproval?keycore::ConfigGestureSpec{keycore::ConfigGestureKind::SingleHold,1u,3000u,0u}:keycore::ConfigGestureSpec{keycore::ConfigGestureKind::ChordHold,ConfigApprovalKeys,3000u,150u};
constexpr std::uint32_t ConfigInitialWaitMs=30000u, ConfigSessionMs=300000u, ConfigSaveMs=30000u;
static_assert(keycore::ConfigGesture::validSpec(ConfigEntryGesture,ConfigAllowedKeys),"invalid local Basic entry gesture");
static_assert(ConfigEntryGesture.kind==keycore::ConfigGestureKind::ChordHold && ConfigEntryGesture.holdMs>=1000u,"Basic entry must be deliberate");
static_assert(keycore::ConfigGesture::validSpec(ConfigApprovalGesture,ConfigSourceKeys),"invalid local config approval gesture");
static_assert(keycore::ConfigTimedPermission::validDurations(ConfigSessionMs,ConfigSaveMs),"invalid config approval durations");
static_assert(ConfigInitialWaitMs>=1000u && ConfigInitialWaitMs<=30000u,"invalid initial approval deadline");
static_assert(ConfigInitialWaitMs>ConfigApprovalGesture.holdMs+100u && ConfigSaveMs>ConfigApprovalGesture.holdMs+100u,"approval deadline too short");
}
