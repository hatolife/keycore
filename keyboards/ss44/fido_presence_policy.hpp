#pragma once
#include "board.hpp"
#include <physical_presence_bridge.h>
namespace ss44 {
// 明示実験版の既定候補。通常版はBOOTSELのまま。
constexpr keycore::PresencePolicy FidoPolicy{keycore::PresenceMode::Hold,1ull<<20,1000u};
constexpr bool FidoSuppress=true;
constexpr std::uint32_t FidoCaptureMask=FidoPolicy.mode==keycore::PresenceMode::Any?ConfigAllowedKeys:static_cast<std::uint32_t>(FidoPolicy.keys);
static_assert(keycore::PhysicalPresence::valid(FidoPolicy,ConfigAllowedKeys),"invalid FIDO local presence policy");
static_assert(FidoPolicy.mode==keycore::PresenceMode::Any || FidoPolicy.mode==keycore::PresenceMode::Key || FidoPolicy.mode==keycore::PresenceMode::Hold || FidoPolicy.mode==keycore::PresenceMode::Chord,"local FIDO presence requires local matrix");
static_assert(FidoPolicy.mode==keycore::PresenceMode::Any || !(FidoCaptureMask&(ConfigEntryKeys|ConfigApprovalKeys)),"FIDO and setting approval keys overlap");
}
