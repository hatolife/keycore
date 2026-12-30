#pragma once
#include "../../auth/element/credential_command.hpp"
#include "ctap_verification.hpp"

namespace keycore { namespace rp2350 {
using CredentialVerification=CtapVerification<CredentialCommand,1>;
}}
