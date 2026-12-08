#pragma once
#include <stdbool.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
bool keycore_presence_begin(uint32_t now,uint32_t timeout);
// 0は待機中、1は承認成立、2は拒否または失効。
int keycore_presence_poll(bool bootsel,uint32_t now);
void keycore_presence_end(void);
// 上流の待機結果を通知用に記録する。承認証拠には使用しない。
void keycore_presence_end_at(int result,uint32_t now);
#ifdef __cplusplus
}
#include "physical_presence.hpp"
namespace keycore {
struct PresenceInput {
	std::uint64_t localPressed=0;
	bool dedicated=false, trusted=false, settingActive=false;
};
struct PresenceBoard {
	PresencePolicy policy{};
	std::uint64_t localKeys=0;
	bool bootselAvailable=true, dedicatedAvailable=false;
	PresenceInput (*read)()=nullptr;
};
// 信頼済みボードコードからのみ、認証要求の外で設定する。
bool configurePresence(const PresenceBoard& board);
// 保護方針の復元・確定結果が不明なら、信頼済みボード処理から物理承認を停止する。
void blockPresenceConfiguration();
bool presenceActive();
PresenceEvent presenceStatus();
bool presenceGestureArmed();
bool presenceGestureComplete();
PresenceEvent presenceNotice(std::uint32_t now);
}
#endif
