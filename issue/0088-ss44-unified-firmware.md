# 0088 SS44左右共通ファームウェア

親: [0019 SS44サンプルキーボードへの製品機能統合](0019-ss44-consumer.md)
状態: 完了
進捗: 共通UF2実装・ホスト試験・固定依存ARM生成・SHA256/予約領域検査完了。実機検証は0068へ移管（未実施）。

## 調査

- [SS44既存Vial-QMK設定](https://github.com/hatolife/ss44/blob/main/firmware/vial-qmk/keyboards/ss44/config.h) はMASTER_LEFT。左右同一基板、専用左右識別端子なし、TRRSで5V共有。USBは左に接続する。
- [QMK split](https://docs.qmk.fm/features/split_keyboard) はUSB検出・専用ピン・マトリクス・EEPROMによる役割/左右識別を区別する。既存SS44の固定左運用を踏襲する。
- [ZMK split](https://zmk.dev/docs/features/split-keyboards) は通常Central/Peripheral別ビルド。
- KeyCoreではUSB通信の証拠を起動時に観測する。単なる給電では判定しない。物理側の識別は左USB固定という運用に依存する。

## 完了条件

- [x] 既存ボード・他FWの方式を調査し、基板変更不要の方式を選択する。
- [x] 同一バイナリ内にMaster/Slaveを含め、起動時に一度だけ役割を決める。Slaveでは認証・設定・Flash初期化前に分岐し、既存走査・v1/v2応答を共用する。
- [x] 既存固定役割版と別の明示ビルド経路を用意する。
- [x] ホスト試験、最新固定依存ARMビルド・容量確認。
- [x] 実機のみの残作業を[0068](0068-split-hardware.md)へ移管する（実機試験自体は未実施）。

USB両側同時接続・稼働中TRRS挿抜・右USB接続は非対応。役割変更による認証情報の共有・複製は行わない。物理左右識別の証拠がないため、任意側USB接続を保証しない。USBリセットと2回の異なるSOF観測を条件とする暫定方式は固定SDKレジスタに基づく独自実装であり、QMKコードのコピーではない。ARM/実機確認前の評価構成とする。

## ホスト試験

`boot_role.hpp` と `test_boot_role.cpp` をGit blob SHAと照合したローカル環境でGCC/Clang C++14、-Wall -Wextra -Werror -pedantic、ASan/UBSan各PASS。給電のみ、バスリセットなし、同一フレーム、再リセット、SOF周回を検査した。実USBレジスタ・RP2040起動・全体回帰の試験とは区別する。

## 統合生成

`scripts/build-ss44-initial.sh` と生成専用Actionsワークフローを追加する。既存SS44 NCM/KCHI/Tap Dance評価構成へ共通役割選択を組み合わせる。生成結果と実機合否は別に記録する。

## 生成・移管結果（2026-12-06）

初期統合版ARM生成 [run 47640856096](https://github.com/hatolife/KeyCore/actions/runs/47640856096) 成功。生成専用ブランチコミット `996e98e0c8bcecdce3ca49c3a28533dc12ac9f11`（mainの実装コミット `f5964de7137a6aad12a6e007d915af55b536580a`）。[artifact 15984265904](https://github.com/hatolife/KeyCore/actions/runs/47640856096/artifacts/15984265904)。取得ZIP SHA256 `ab5d822ff41cd6f5a5f20dc5d2cd31aee7374b4a672bf4203950accecbcbe734`、UF2 SHA256 `c9a7e3cdc4d86e552256d4ac820b00abe4be63a7201b59a7ccc9ad8629a317a7`。両者照合、48KiB予約領域検査2619ブロックPASS。Flash 670464/999424B、静的RAM 236996/270336B（未配置33340B）。実行時RAM余裕・実機USB検出・入力・認証・管理操作は未測定・未試験。
修正済み生成ソースのSS44 Clang ASan/UBSan CTest 30/30、ステージング2/2、Node.js Manager編集試験、生成同期検査が成功。実機では起動時2秒以内のUSB検出が成立するかを確認する。実機以外の担当作業を完了とし、実機は0068へ分離する。
