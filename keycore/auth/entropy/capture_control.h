#pragma once
#include <stdbool.h>
#ifdef __cplusplus
extern "C" {
#endif
// 信頼済みの明示操作からキーボードタスクと同じ実行文脈で呼ぶ。
bool keycore_entropy_capture_begin(void);
bool keycore_entropy_capture_finish(void);
void keycore_entropy_capture_cancel(void);
bool keycore_entropy_capture_blocked(void);
#ifdef __cplusplus
}
#endif
