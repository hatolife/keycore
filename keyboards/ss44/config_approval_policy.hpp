#pragma once
#include "board.hpp"
#include <keycore/config_gesture.hpp>
#include <keycore/config_timed_permission.hpp>
namespace ss44 {
// フォーク側のボード定義で変更する。ホストから書き換えない。
constexpr keycore::ConfigGestureSpec ConfigEntryGesture{keycore::ConfigGestureKind::ChordHold,ConfigEntryKeys,3000u,150u};
constexpr keycore::ConfigGestureSpec ConfigApprovalGesture{keycore::ConfigGestureKind::ChordHold,ConfigApprovalKeys,3000u,150u};
constexpr std::uint32_t ConfigInitialWaitMs=30000u, ConfigSessionMs=300000u, ConfigSaveMs=30000u;
static_assert(keycore::ConfigGesture::validSpec(ConfigEntryGesture,ConfigAllowedKeys),"invalid local Basic entry gesture");
static_assert(ConfigEntryGesture.kind==keycore::ConfigGestureKind::ChordHold && ConfigEntryGesture.holdMs>=1000u,"Basic entry must be deliberate");
static_assert(keycore::ConfigGesture::validSpec(ConfigApprovalGesture,ConfigAllowedKeys),"invalid local config approval gesture");
static_assert(keycore::ConfigTimedPermission::validDurations(ConfigSessionMs,ConfigSaveMs),"invalid config approval durations");
static_assert(ConfigInitialWaitMs>=1000u && ConfigInitialWaitMs<=30000u,"invalid initial approval deadline");
static_assert(ConfigInitialWaitMs>ConfigApprovalGesture.holdMs+100u && ConfigSaveMs>ConfigApprovalGesture.holdMs+100u,"approval deadline too short");
}
