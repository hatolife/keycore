#pragma once
#include <cstdint>
namespace keycore {
// Waitingは直前の全解放証拠が有効な応答待ちであり、新規出力の許可ではない。
enum class SplitReleaseState : std::uint8_t { Unavailable, Waiting, Released };
}
