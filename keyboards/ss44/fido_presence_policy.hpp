#pragma once
#include "board.hpp"
#include <physical_presence_bridge.h>
namespace ss44 {
// 明示選択したローカル承認構成のボード既定値。通常版はBOOTSELのまま。
#ifndef SS44_FIDO_PRESENCE_MODE
#define SS44_FIDO_PRESENCE_MODE 2
#endif
#ifndef SS44_FIDO_PRESENCE_KEYS
#define SS44_FIDO_PRESENCE_KEYS (1ull<<20)
#endif
#ifndef SS44_FIDO_PRESENCE_HOLD_MS
#define SS44_FIDO_PRESENCE_HOLD_MS 1000u
#endif
#ifndef SS44_FIDO_INPUT_POLICY
#define SS44_FIDO_INPUT_POLICY 1
#endif
#ifndef SS44_FIDO_NOTICE_STYLE
#define SS44_FIDO_NOTICE_STYLE 1
#endif
static_assert(SS44_FIDO_PRESENCE_MODE>=0 && SS44_FIDO_PRESENCE_MODE<=3,"unsupported local presence mode");
static_assert(SS44_FIDO_INPUT_POLICY>=0 && SS44_FIDO_INPUT_POLICY<=2,"invalid FIDO input policy");
static_assert(SS44_FIDO_NOTICE_STYLE>=0 && SS44_FIDO_NOTICE_STYLE<=2,"invalid FIDO notice style");
static_assert(SS44_FIDO_PRESENCE_HOLD_MS<=10000u,"invalid FIDO hold time");
constexpr keycore::PresencePolicy FidoPolicy{static_cast<keycore::PresenceMode>(SS44_FIDO_PRESENCE_MODE),SS44_FIDO_PRESENCE_KEYS,SS44_FIDO_PRESENCE_HOLD_MS};
enum class FidoInputPolicy : std::uint8_t { Forward, Suppress, SuppressOnSuccess };
constexpr FidoInputPolicy FidoInput=static_cast<FidoInputPolicy>(SS44_FIDO_INPUT_POLICY);
enum class FidoNoticeStyle : std::uint8_t { None, Rgb, Mono };
constexpr FidoNoticeStyle FidoNotice=static_cast<FidoNoticeStyle>(SS44_FIDO_NOTICE_STYLE);
static_assert(static_cast<unsigned>(FidoNotice)<=2,"invalid FIDO notice style");
constexpr bool FidoSuppress=FidoInput==FidoInputPolicy::Suppress;
constexpr bool FidoConditional=FidoInput==FidoInputPolicy::SuppressOnSuccess;
static_assert(static_cast<unsigned>(FidoInput)<=2,"invalid FIDO input policy");
static_assert(!FidoConditional || FidoPolicy.mode==keycore::PresenceMode::Hold || FidoPolicy.mode==keycore::PresenceMode::Chord,"conditional suppression requires hold or chord");
constexpr std::uint32_t FidoCaptureMask=FidoPolicy.mode==keycore::PresenceMode::Any?ConfigAllowedKeys:static_cast<std::uint32_t>(FidoPolicy.keys);
static_assert(keycore::PhysicalPresence::valid(FidoPolicy,ConfigAllowedKeys),"invalid FIDO local presence policy");
static_assert(FidoPolicy.mode==keycore::PresenceMode::Any || FidoPolicy.mode==keycore::PresenceMode::Key || FidoPolicy.mode==keycore::PresenceMode::Hold || FidoPolicy.mode==keycore::PresenceMode::Chord,"local FIDO presence requires local matrix");
static_assert(FidoPolicy.mode==keycore::PresenceMode::Any || !(FidoCaptureMask&(ConfigEntryKeys|ConfigApprovalKeys)),"FIDO and setting approval keys overlap");
static_assert(!FidoConditional || (FidoCaptureMask && ((FidoCaptureMask&(FidoCaptureMask-1u))==0 || ((FidoCaptureMask&(FidoCaptureMask-1u))&((FidoCaptureMask&(FidoCaptureMask-1u))-1u))==0)),"conditional capture supports at most two keys");
}
