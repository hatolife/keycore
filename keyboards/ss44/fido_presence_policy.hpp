#pragma once
#include "board.hpp"
#include <physical_presence_bridge.h>
namespace ss44 {
// 明示実験版の既定候補。通常版はBOOTSELのまま。
constexpr keycore::PresencePolicy FidoPolicy{keycore::PresenceMode::Hold,1ull<<20,1000u};
enum class FidoInputPolicy : std::uint8_t { Forward, Suppress, SuppressOnSuccess };
constexpr FidoInputPolicy FidoInput=FidoInputPolicy::Suppress;
enum class FidoNoticeStyle : std::uint8_t { None, Rgb, Mono };
constexpr FidoNoticeStyle FidoNotice=FidoNoticeStyle::Rgb;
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
