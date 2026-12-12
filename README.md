# KeyCore

認証機能を基本機能として備える、組み合わせ可能なキーボードファームウェアフレームワーク。

**Keyboard × Authentication × Management**

プロジェクトの目的、対象ユーザー、設計思想、開発マイルストーンは [KeyCoreの全体構想](docs/README.md) を参照。

KeyCore の共通実装は SS44 などの個別キーボードから独立させる。SS44固有実装は `keyboards/ss44/` に移管済み。共通ファームウェアは `keycore/` に配置し、外部プロジェクトからの利用も維持する。詳細は [移管計画0051](issue/0051-repository-layout.md)。

KeyCore本家の `keyboards/` は利用方法を示すサンプル専用とする。SS44は実用的なサンプル・参照実装であり、QMK Firmwareのように多数のキーボードを本家で管理することは目指さない。利用者はKeyCoreをForkし、自分のリポジトリの `keyboards/<キーボード名>/` に固有のボード定義・コード・設定を配置する。本家への登録は不要。詳細は [0075](issue/0075-keyboard-repository-policy.md)。

## 現在の目標

Raspberry Pi Pico (RP2040) で Pico Fido の FIDO2/U2F 認証機能を単独で動作させる。キーボードとの統合はその後に行う。

## リポジトリ構成

- `keycore/`: 共通CMakeライブラリ・認証・モジュール・プラットフォーム・Pico例。
- `keyboards/ss44/`: SS44のサンプルボード実装と独立ホスト試験。
- `scripts/`, `tests/`, `tools/`, `configurator/`: リポジトリ共通の試験、生成、管理・設定ツール。
- `issue/`, `docs/`, `.github/`: 共通管理。

ルートのCMakeは共通ホスト試験用で、外部の `add_subdirectory()` からのターゲット利用も維持する。直接共通実装を利用する場合は `keycore/` を指定する。ローカル試験・生成のコマンドは引き続きリポジトリルートで実行する。

## ビルド・試験

GitHub Actions は当面 UF2 等の生成物作成専用とする。試験はローカルで実行する。

Windows (WSL 2) での環境構築は [WSLビルド環境構築手順](docs/build-wsl.md) を参照。リポジトリルートから依存導入・ホストツール構築・基本4構成のUF2生成を一括実行できる。

```sh
sh scripts/build-wsl.sh --install-deps
```

依存導入済みなら `sh scripts/build-wsl.sh`、ホストツールのみは `sh scripts/build-wsl.sh setup`、実験構成を含む生成は `sh scripts/build-wsl.sh all` を使用する。

上流の採用コミットは scripts/upstream-lock.sh に固定した。ARM GCC、CMake、Ninja を用意し、sh scripts/fetch-upstream.sh で取得する。picotool 2.1.1 も必要。

```sh
export PICO_FIDO_DIR="$PWD/third_party/local/pico-fido"
export PICO_SDK_PATH="$PWD/third_party/local/pico-sdk"
sh scripts/build-auth.sh baseline
sh scripts/build-auth.sh minimal
sh scripts/build-auth.sh integrated
```

baseline は上流参照版（物理承認省略の可能性があるため使用しない）。minimal は OATH/OTP 無効・FIDO HIDのみ・物理承認強制。integrated はさらにGPIO2/3/4の3キーとKeyboard HIDを追加した試作。Pico 1 の初回書込み・認証確認は [実機試験手順](issue/0005-pico-hardware-test.md) を参照。

UF2 のみ必要な場合は [Build Pico 1 UF2](https://github.com/hatolife/keycore/actions/workflows/build-uf2.yml) を手動実行する。ホスト試験は sh scripts/test-auth-host.sh をローカルで実行する（Linux の TPM2-TSS 等が必要）。

## USBからBOOTSELに切り替える開発用UF2

KeyCoreのUSBリセット機能で、Debianから物理ボタンなしのBOOTSEL切替を試験できる。以下の開発用ビルドで明示的に有効にする。

```sh
# Pico 1。キーボード・設定HID付き試作は minimal を integrated に変更する。
KEYCORE_USB_BOOTSEL=1 sh scripts/build-auth.sh minimal
# Waveshare RP2350-Zeroの最小認証構成。
KEYCORE_USB_BOOTSEL=1 KEYCORE_PICO_BOARD=waveshare_rp2350_zero sh scripts/build-auth.sh minimal
# Raspberry Pi Pico 2の最小認証構成。
KEYCORE_USB_BOOTSEL=1 KEYCORE_PICO_BOARD=pico2 sh scripts/build-auth.sh minimal
```

生成先は `build/<基板>-minimal-usb-bootsel/pico_fido.uf2`。`<基板>` は `pico`、`waveshare_rp2350_zero`、`pico2` のいずれか。初回書込みには、その基板の既存ファームウェアが提供するBOOTSEL切替か、基板のBOOT操作を使う。

USBアクセス権のあるDebianの端末で `picotool reboot -u -f` を実行し、`lsusb` で `2e8a:0003`（Pico 1）または `2e8a:000f`（RP2350搭載基板）を確認する。複数台を接続している場合は `picotool reboot -u -f --bus <バス番号> --address <デバイス番号>` で対象を指定する。切替要求自体でフラッシュを消去することはない。

USBにアクセスできるPCが書込みモードへ移行できるため、テスト用認証情報だけを扱う開発構成に使用する。通常ビルドでは既定で無効。認証処理中やフラッシュ処理が残っている間は切替を拒否する。

RP2350-Zeroの実機では、FIDO GetInfoの実行後にボタンなしの切替を確認した。BOOTSELのUF2ドライブへのコピーで再書込みし、自動起動と読み戻し照合が成功した。`picotool load` は書込み前の容量推定で保護領域を読み取ろうとして失敗する。詳細は [0119](issue/0119-usb-bootsel-hardware.md) を参照。

## ローカルホスト試験

```sh
cmake -S . -B build/host -G Ninja
cmake --build build/host
ctest --test-dir build/host --output-on-failure
python3 tests/test_prepare_firmware.py
```

- [モジュール](docs/modules.md)
- [上流実装](docs/upstream.md)
- [設計方針](docs/architecture.md)
- [ロードマップ](docs/roadmap.md)
- [マイルストーン・作業チケット一覧](issue/README.md)
- [未確定仕様の検討事項](issue/0052-spec-decisions.md)
- [初回作業記録](issue/0001-initialize.md)

GitHub連携からの生成確認は専用 artifact-build ブランチの .ci/build-request.txt の変更で起動する。通常の main push/PR では起動しない。この生成確認では配布ライセンスの決定前のため artifact をアップロードせず、ビルドとSHA256をログに残す。

設定HID試作: integrated は通常キー GP2/3/4、設定許可 GP5、認証承認 BOOTSEL。設定はRAMのみ。詳細は [設定プロトコル](docs/configuration.md)、[Vial移行](docs/vial-import.md)。最終実機試験までUSB実機接続は不要。

オフライン編集: [configurator/index.html](configurator/index.html) をローカルブラウザで開く。Vialインポート済みKCKMを編集可能。USB送信は未実装。

ローカル回帰試験をまとめて実行: `sh scripts/test-local.sh all` (Linux GCC/Clang・ASan/UBSan・Python・Chromium/Playwright)。`host` は通常ホスト試験、`sanitized` はブラウザ以外をサニタイザ付きで試験する。上流認証エミュレーションは別途。

上流ソース取得後のローカル単体試験: `PICO_FIDO_DIR=/path/to/pico-fido sh scripts/test-auth-host.sh unit` または `sanitized`。TPM2-TSSがない環境でも独立した5試験を実行できる。`full` は完全エミュレーターもビルドする（TPM2-TSS開発用ライブラリ必要）。どのモードもCTAP E2Eは別工程。

実機不要作業の進捗: [0014](issue/0014-prehardware-a-g.md)。上流基本CTAP2のホスト試験手順: [docs/ctap-host.md](docs/ctap-host.md)。設定HIDのPC側CLIは tools/config_client.py (hidapi必要、RAM編集のみ)。SS44の実装・ビルド手順は [keyboards/ss44](keyboards/ss44/README.md)。旧 [keycore-preview](https://github.com/hatolife/ss44/tree/keycore-preview/firmware/keycore) は移管元の履歴として維持する。

## ライセンス

独自著作部分は [MIT](LICENSE)。SS44既定配列・上流由来コードは元のライセンスを維持する。適用範囲は [NOTICE.md](NOTICE.md)、外部依存と統合ファームウェアの監査は [docs/license-audit.md](docs/license-audit.md)。統合UF2をMIT単独で配布しない。固定上流の初期構成監査（0002）は完了、最終製品構成の確認（0022）まで公式配布は保留する。外部ライセンス本文は [LICENSES](LICENSES/README.md)。
