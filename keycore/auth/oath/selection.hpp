#pragma once
#include <cstdint>
namespace keycore {
enum class OathKind : std::uint8_t { Totp, Hotp };
// 共通モジュールの明示選択。製品APIの公開は別途権限と保存基盤の検証を要する。
inline constexpr bool oathSelected(OathKind kind){
	switch(kind){
	case OathKind::Totp:
#if defined(KEYCORE_OATH_TOTP) && KEYCORE_OATH_TOTP
		return true;
#else
		return false;
#endif
	case OathKind::Hotp:
#if defined(KEYCORE_OATH_HOTP) && KEYCORE_OATH_HOTP
		return true;
#else
		return false;
#endif
	}
	return false;
}
}
