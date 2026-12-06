# 0088 SS44左右共通ファームウェア

親: [0019 SS44サンプルキーボードへの製品機能統合](0019-ss44-consumer.md)
状態: 作業中
進捗: 起動時USB役割判定・共通Slaveループ・明示UF2生成経路実装、C++14役割判定GCC/Clang試験合格、ARM・実機未確認。

## 調査

- [SS44既存Vial-QMK設定](https://github.com/hatolife/ss44/blob/main/firmware/vial-qmk/keyboards/ss44/config.h) はMASTER_LEFT。左右同一基板、専用左右識別端子なし、TRRSで5V共有。USBは左に接続する。
- [QMK split](https://docs.qmk.fm/features/split_keyboard) はUSB検出・専用ピン・マトリクス・EEPROMによる役割/左右識別を区別する。既存SS44の固定左運用を踏襲する。
- [ZMK split](https://zmk.dev/docs/features/split-keyboards) は通常Central/Peripheral別ビルド。
- KeyCoreではUSB通信の証拠を起動時に観測する。単なる給電では判定しない。物理側の識別は左USB固定という運用に依存する。

## 完了条件

- [x] 既存ボード・他FWの方式を調査し、基板変更不要の方式を選択する。
- [x] 同一バイナリ内にMaster/Slaveを含め、起動時に一度だけ役割を決める。Slaveでは認証・設定・Flash初期化前に分岐し、既存走査・v1/v2応答を共用する。
- [x] 既存固定役割版と別の明示ビルド経路を用意する。
- [ ] ホスト試験、最新固定依存ARMビルド・容量確認。
- [ ] 同じUF2を左右に書き込み、USB左接続で左右入力・認証・Managerを実機確認する（0064/0068）。遅延USB・再接続・単独左・誤接続条件も確認する。

USB両側同時接続・稼働中TRRS挿抜・右USB接続は非対応。役割変更による認証情報の共有・複製は行わない。物理左右識別の証拠がないため、任意側USB接続を保証しない。USBリセットと2回の異なるSOF観測を条件とする暫定方式は固定SDKレジスタに基づく独自実装であり、QMKコードのコピーではない。ARM/実機確認前の評価構成とする。

## ホスト試験

`boot_role.hpp` と `test_boot_role.cpp` をGit blob SHAと照合したローカル環境でGCC/Clang C++14、-Wall -Wextra -Werror -pedantic、ASan/UBSan各PASS。給電のみ、バスリセットなし、同一フレーム、再リセット、SOF周回を検査した。実USBレジスタ・RP2040起動・全体回帰の試験とは区別する。

## 統合生成

`scripts/build-ss44-initial.sh` と生成専用Actionsワークフローを追加する。既存SS44 NCM/KCHI/Tap Dance評価構成へ共通役割選択を組み合わせる。生成結果と実機合否は別に記録する。
