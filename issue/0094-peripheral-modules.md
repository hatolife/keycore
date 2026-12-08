# 0094 RP2040対応追加周辺機器モジュール

親: [0089 M4 RP2040拡張](0089-expansion.md)
状態: 作業中
進捗: RTC期限再検査・Pico 1独立評価版・容量比較を追加、GCC/Clang ASan/UBSan合格。ARM生成要求済み、製品・実機未受入。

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

## 2026-12-08 追加評価

- RTC照合の前後で同じ単調時計を取得する方式へ変更。通信全体10ms超、時計逆行、取得途中の期限/誤差超過、TOTP境界の跨ぎを拒否。RTCの秒区間と推定時刻の誤差区間を比較し、重ならなければ無効化する。
- 更新済みソースのGCC/Clang C++14厳格警告付き個別試験各2/2 PASS。実際のKeyCore CMake定義（blob ed2abc1）を用いた独立選択/非選択構成とASan/UBSan付きCTest各2/2 PASS。全リポジトリ回帰ではない。通常のモジュール選択回帰へ試験を追加。
- [独立Pico 1評価版](../keycore/examples/pico-peripheral/CMakeLists.txt)と[生成スクリプト](../scripts/build-peripheral-evaluation.sh)を追加。基準/RTCのC++14 SDK模擬コンパイル各2/2 PASS、sh構文検査PASS。実SDK・ARM生成は別途確認する。
- 生成専用ブランチ artifact-build-peripheral-0094、commit d6f1137 の[ARM生成run 47993038534](https://github.com/hatolife/keycore/actions/runs/47993038534)を起動。テストはCIへ移さずUF2/ELF/資源レポートの生成だけを行う。起動確認時は実行中であり、生成成功・容量値は未確認。
- 評価はPico 1のGP4/GP5 (I2C0)、GP0/GP1 (UART)のみ。SS44配線・正式採用・購入は変更しない。評価版の自己照合はRTC由来の模擬時刻であって独立時刻の信頼性を保証しない。実機前提と手順は設計資料へ追記。
