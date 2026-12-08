# 0094 RP2040対応追加周辺機器モジュール

親: [0089 M4 RP2040拡張](0089-expansion.md)
状態: 完了
進捗: 選択式RTC・I2C共通実装、ホスト回帰・Pico 1 ARM生成・容量/ハッシュ照合完了。実機評価は0113、製品採用は任意。

- [x] 外部RTCによるTOTP時刻補助の共通実装。既存の認証済み同期との照合に限定し、OSF・通信失敗・時刻差・不正日付を拒否する。
- [x] 指紋センサー等のI2C/SPI/GPIOインターフェースと信頼境界の評価。単なるセンサー応答を本人認証とみなさない。
- [x] ボード別の任意選択、GPIO/バス競合・追加電流予算検査、期限付きRP2040 I2Cポート、ホスト負試験。
- [x] 固定Pico SDKでのARM生成、リンク・Flash/RAM差分、既定構成のホスト回帰。
- [x] 評価構成のボード選択・実機試験手順を確定し、未実施の電源・実電流・精度・電源断・バス復旧評価を0113へ移管する。製品部品採用は未決定で、必須機能にしない。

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

## 2026-12-08 最終ソフトウェア検証・実機移管

- [ARM生成run 47993038534](https://github.com/hatolife/keycore/actions/runs/47993038534)成功。固定SDKの生成コミット `d6f11374f8caf66479fae9eedca07ca488a9214d`、[artifact 16138022901](https://github.com/hatolife/keycore/actions/runs/47993038534/artifacts/16138022901)。ZIP SHA256 `7312596df28fe7406e7c952b356dbe74734144e788026b17ef19e8bd714527a1`。ZIPを取得しSHA256、両UF2のSHA256・RP2040 family ID・ブロック構造/アドレス境界・ARM ELF形式を独立照合した。
- Flash占有範囲は8704→22016B（+13312B）、静的RAMは2004→2012B（+8B）。単体評価の差分であり、製品の実行時RAM・スタック余裕ではない。基準UF2 SHA256 `f5bb9fefc661d8155dd6a997b3a6b6d92d1799d6f62996f23a00876fb9ab5cf0`、RTC版 `3edf699a1e30c3c654ab8782c96d42364de1c963eb7e65338184658ff496c4ab`。
- 固定ソース `4c5ac2927427c654f7424bf351f6238105a756cb` を[ソース生成run 47994197005](https://github.com/hatolife/keycore/actions/runs/47994197005)で取得し、ZIP・tar.gzのハッシュを照合。ローカルで `CMAKE_BUILD_PARALLEL_LEVEL=5 sh scripts/test-local.sh host` を実行し終了0。共通135/135、SS44既定35/35、拡張6/6、Python unittest 61組339件（モジュール選択9件を含む）と実行対象のNode.js/暗号/生成物検査が合格。GCC/Clang C++14 ASan/UBSanの周辺機器個別各2/2も合格。実ブラウザ、固定上流FIDO試験、OpenPGP.js相互運用、実機は同スクリプトの明示SKIP。全環境・全製品構成の合格を意味しない。
- 0089の任意追加候補方針に従い、DS3231は参照実装、指紋センサーはインターフェースと信頼境界評価までとする。既定無効、製品採用・購入・配線変更なし。RTCの補助照合は既存の認証済み同期と権限を緩和しない。製品への採用時は対象ボードの統合・検証を追加し、高保証生体認証は0097で扱う。
- 共通実装、ホスト回帰、評価ARM生成・照合を完了したため、本票を完了とする。未実施の実機評価は[0113](0113-m4-hardware-acceptance.md)へ移管し、部品採用・実機合格とはしない。不具合があれば本票を再開する。
