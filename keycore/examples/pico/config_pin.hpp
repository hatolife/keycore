#pragma once
namespace keycore {
// Pico NCM評価版だけ隣接する物理2番と3番で設定操作できるようにする。
#ifdef KEYCORE_MANAGER_NCM_PREVIEW
constexpr unsigned PicoConfigPin=1;
#else
constexpr unsigned PicoConfigPin=5;
#endif
}
