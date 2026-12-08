# 0094 RP2040対応追加周辺機器モジュール

親: [0089 M4 RP2040拡張](0089-expansion.md)
状態: 作業中
進捗: RTC補助照合・RP2040 I2Cポート・資源競合検査のGCC/Clang模擬試験合格。実SDK ARM・製品配線・実機残り。

- [x] 外部RTCによるTOTP時刻補助の共通実装。既存の認証済み同期との照合に限定し、OSF・通信失敗・時刻差・不正日付を拒否する。
- [x] 指紋センサー等のI2C/SPI/GPIOインターフェースと信頼境界の評価。単なるセンサー応答を本人認証とみなさない。
- [x] ボード別の任意選択、GPIO/バス競合・追加電流予算検査、期限付きRP2040 I2Cポート、ホスト負試験。
- [ ] 固定Pico SDKでのARM生成、リンク・Flash/RAM差分、既定構成の全回帰。
- [ ] ボード別の部品採否・電源・ピン・実電流・精度・電源断・バス復旧評価。採用構成の実機検証は0113配下で管理する。

## 2026-12-08 実装・検証

- `keycore/modules/peripheral/peripheral.hpp` に共通ポート、資源検査、DS3231読み取り、RtcClockGuardを追加。`KEYCORE_MODULES` で任意選択、既定は無効。
- `keycore/platform/rp2040/peripheral_i2c.hpp` に同一絶対期限のレジスタ読取り、部分転送拒否、失敗後停止を追加。専有バスの初期化・復旧はボード責務。
- `tests/peripheral.cpp` と `tests/peripheral_rp2040.cpp` はGCC/ClangのC++14（-Wall -Wextra -Werror -pedantic）で個別合格。実機・実SDKではなくホスト/SDK模擬試験。CMakeに任意選択時のみ試験を登録。
- 詳細は[周辺機器モジュール](../docs/peripheral-modules.md)。DS3231は参照部品であって採用決定ではない。RTC単独で認証済み時刻を復元せず、既存の時刻期限・権限を緩和しない。
- 高保証生体認証は0097、新規基板は0083。購入・製品有効化なし。実SDKと対象ボードがないためARM・実機・実資源評価を未実施として維持する。
