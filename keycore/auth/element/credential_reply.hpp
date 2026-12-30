#pragma once
#include <array>
#include <cstdint>

namespace keycore {
struct CredentialReply {
	std::array<std::uint8_t,416> bytes{};
	std::uint16_t size=0;
};
}
