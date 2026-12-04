# 0086 Pico 1 初回実機検証の準備

状態: 完了
進捗: 最小認証版UF2を取得・照合し、ローカル試験と書込み手順を記録。実機検証は0005。

親: [0014](0014-prehardware-a-g.md)

## 完了条件

- [x] Pico 1 最小認証構成のUF2を生成し、識別情報と書込み手順を記録する。
- [x] ローカル回帰の結果と未実行項目を記録する。
- [x] 実機の合否は [0005](0005-pico-hardware-test.md) に集約する。

## 生成物

[Build Pico 1 UF2](https://github.com/hatolife/keycore/actions/runs/47351415208) で
KeyCore `723ae75d38ba16047a06c033fa235d37bdf47766` と固定上流から生成した。
[試験用アーカイブ](https://github.com/hatolife/keycore/actions/runs/47351415208/artifacts/15850940179)
の保存期限は 2026-12-11 23:15 JST。ローカル展開先は `build/hardware-readiness/pico-uf2/`。

- 書込み対象は `keycore-pico-minimal.uf2`。SHA-256 は `f423587980b09a2e3a458fba5f8fd76715b3e44bcf8f29fd1976cd2e0c34ae09`。
- ZIPのSHA-256・格納された全UF2のSHA-256・ソースコミットを照合した。認証用Flash領域の使用量は447,232バイトで、予算1,048,576バイト内。
- Actionsは生成・保管に使用した。書込み手順と実機試験項目は [0005](0005-pico-hardware-test.md) を参照。

## ローカル試験

- `CMAKE_GENERATOR=Ninja sh scripts/test-local.sh host` を固定版Pico Fidoで実行。KeyCore CTest 105件、SS44 CTest 27件、製品物理承認の模擬試験（GCC・Clangで最小版各5ケース、統合版各8ケース）、Python・Node回帰を確認した。
- 固定版Pico Fidoのアーカイブは [生成run](https://github.com/hatolife/keycore/actions/runs/47351622733) から取得。ZIP、tar.gz、Pico Fido・Pico Keys SDKとその依存のツリーSHAを照合した。`sh scripts/test-auth-host.sh` の認証単体試験5件は成功。
- ブラウザUI一式、OpenPGP.js相互運用、CTAPエンドツーエンドは未実行。
- Pico 1のCDC列挙を確認。既存ファームウェアの上書き、FIDO HID列挙、FIDO2/U2F、PIN、BOOTSEL承認、永続性は未実施。実機結果は [0005](0005-pico-hardware-test.md) に記録する。SS44製品統合の残りは [0019](0019-ss44-consumer.md) で継続する。
