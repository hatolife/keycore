#pragma once
#include "../../auth/element/assertion_command.hpp"
#include "ctap_verification.hpp"

namespace keycore { namespace rp2350 {
using AssertionOperation=CtapOperation;
using AssertionVerification=CtapVerification<AssertionCommand,2>;
}}
