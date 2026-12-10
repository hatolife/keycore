# KeyCore WSLビルド環境構築手順

対象: Windows 11 x64 / WSL 2 / Ubuntu 24.04 LTS（CI基準）、Ubuntu 26.04 LTS（基本4構成の生成確認済み）  
実ビルド確認: KeyCore `d79f7cbd2384029814005db0f44592e75df11568`（2026-12-06）

## 1. 概要

Windows上のWSLでKeyCoreのRP2040向けファームウェアをビルドし、UF2を生成する。Raspberry Pi Pico、SS44の左右分割構成、実験的な48KiB履歴版を対象とする。C++ホスト試験もWSLで実施できる。

| 項目 | 使用するもの |
| --- | --- |
| OS | WSL 2 / Ubuntu 24.04 LTS または Ubuntu 26.04 LTS |
| ホストコンパイラ | GCC / G++、必要に応じてClang |
| ARMクロスコンパイラ | arm-none-eabi-gcc / g++ |
| ビルドシステム | CMake / Ninja |
| スクリプト | POSIX sh / Python 3 |
| SDK・認証基盤 | Pico SDK / Pico Fido / Pico Keys SDK（固定コミット） |
| UF2生成補助 | picotool 2.1.1 / pioasm 2.1.1（固定コミットから構築） |
| 実機書込み | WindowsのBOOTSELドライブ（別工程） |

既存のUbuntu 26.04 LTSでは、CMake 4系のポリシー指定とGCC 15系向けpioasmの強制インクルードにより、基本4構成のUF2生成を確認した。Ubuntu 24.04は現行CIの基準環境。ブラウザ回帰試験を含む環境を新設する場合はDebian 13も候補となる（第8節）。

ビルドのみなら実機、USBパススルー、Visual Studio、Docker、Codexは不要。ソースはLinux側ファイルシステム（`~/work` 等）に置く。`/mnt/c` 配下をビルドディレクトリにすると、ファイルアクセス性能や権限・大文字小文字の扱いに差が生じるため避ける。

## 一括ビルド（推奨）

リポジトリに含まれる [`scripts/build-wsl.sh`](../scripts/build-wsl.sh) を使用する。WSLとKeyCore作業ツリーが存在することが前提。初回のcloneは第4節を参照。

```sh
cd ~/work/keycore
sh scripts/build-wsl.sh --install-deps basic
```

既に依存パッケージを導入済みなら `--install-deps` は不要。

```sh
sh scripts/build-wsl.sh
sh scripts/build-wsl.sh setup
sh scripts/build-wsl.sh all
sh scripts/build-wsl.sh m4
sh scripts/build-wsl.sh m4-memory
sh scripts/build-wsl.sh --jobs 8 basic
```

| モード | 処理 |
| --- | --- |
| `setup` | 固定上流取得・検証、picotool、pioasmの構築のみ |
| `basic`（既定） | setupに加え、Pico minimal/integrated、SS44共通UF2と比較用master/slaveの計5 UF2生成 |
| `all` | basicに加え、Pico左右分割、SS44予約領域/v2/48KiB履歴、Manager NCM評価版、SS44初期統合版、Pico通常キー承認評価版の計13 UF2生成 |
| `m4` | setupに加え、SS44全入力拡張・可変長履歴・独立スタックの左右共通評価UF2を1件生成 |
| `m4-memory` | M4の実行時RAM計測版を1件生成 |

リポジトリ外に保存した場合は `sh /path/to/build-wsl.sh --repo ~/work/keycore basic` でも実行できる。`--install-deps` 指定時だけsudo/aptを実行する。途中の失敗で停止し、上流ソースの改変、Gitの自動更新、実機書込みは行わない。`all` は比較専用baselineとホスト試験を含まない。生成されたUF2のSHA-256とKeyCoreコミットは `build/wsl-SHA256SUMS` と `build/wsl-keycore-commit.txt` に保存する（最後の成功時の記録）。実験版は評価専用であり、通常の認証器への書込みには使用しない。

### UF2の集約先

`basic` / `all` / `m4` / `m4-memory` のビルド・既存検査がすべて成功すると、今回のUF2だけを `build/uf2/<JST日時>.<短縮コミットSHA>/` にコピーする。`build/uf2/latest/` は最後に集約が成功したディレクトリを指す。過去の成果物は保持し、`setup` では更新しない。

```sh
ls -l build/uf2/latest/
(cd build/uf2/latest && sha256sum -c SHA256SUMS)
explorer.exe "$(wslpath -w "$(readlink -f build/uf2/latest)")"
```

| モード | 集約後のUF2名 |
| --- | --- |
| basic | `keycore-pico-minimal.uf2` |
| basic | `keycore-pico-integrated.uf2` |
| basic | `keycore-ss44-master-fixed.uf2` |
| basic | `keycore-ss44-unified.uf2` |
| basic | `keycore-ss44-slave-fixed.uf2` |
| all追加 | `keycore-pico-local-presence-evaluation.uf2` |
| all追加 | `keycore-pico-split-master.uf2` |
| all追加 | `keycore-pico-split-slave.uf2` |
| all追加 | `keycore-ss44-master-reserved-experimental.uf2` |
| all追加 | `keycore-ss44-master-split-v2-experimental.uf2` |
| all追加 | `keycore-ss44-master-history48-experimental.uf2` |
| all追加 | `keycore-ss44-initial-unified-evaluation.uf2` |
| all追加 | `keycore-pico-manager-ncm-entropy-evaluation.uf2` |
| m4 | `keycore-ss44-m4-unified-evaluation.uf2` |
| m4-memory | `keycore-ss44-m4-unified-memory-evaluation.uf2` |

`m4` と `m4-memory` は既存の `all` の13構成とは別の明示評価モード。`m4-memory` は0050/0073の実行時RAM計測用で、通常M4版とは別名で出力する。両モードでリンク済みELFの8/16KiBスタック予約・非重複・非空ヒープ範囲を必須検査する（実行時の安全余裕は保証しない）。`history48-manifest.json`・`size.json`・`elf-size.json`・`stack-usage.json`・`source-revisions.txt` も集約し、コピー後にKCH v2更新境界を検査する。`m4` では `firmware.elf`、`m4-memory` では `runtime-memory.elf` と `runtime-memory-sbrk.txt` も集約する。両モードでコピーしたELFとUF2の資源報告を再生成し添付レポートと照合する。生成元コミットがビルド開始時と異なる場合、およびビルド中・集約中のHEAD変更も拒否する。すべての集約資料とUF2をSHA256SUMSに記録し、欠落・不一致時はlatestを更新しない。通常版の既定や認証・保護条件は変更しない。M4の実機書込み前には対象構成・保存形式の互換性を確認する。

同じ構成のSS44生成を重ねて実行すると、後から始めた生成は成果物に触れずに終了する。`flock`（util-linux）で出力先をロックするため、エラーが出たら先行ビルドの終了後にやり直す。

集約先には `SHA256SUMS`、`keycore-commit.txt`、`keycore-worktree-status.txt`、`source-paths.tsv`（集約名と元のパス）も保存する。集約処理は実機への書込みや外部配布を行わない。実験版・評価版の利用制限は従来どおり。

以下は一括スクリプトが行う構築の詳細と追加試験の手順である。

## 2. WSLの準備

既にWSL 2が使用可能なら、この節のインストール操作は不要。

Windows PowerShellで確認する。

```powershell
wsl --list --verbose
wsl --list --online
```

新規構築する場合は管理者PowerShellで実行する。既存ディストリビューションは削除しない。

```powershell
wsl --install -d Ubuntu-24.04
```

再起動を求められた場合は再起動し、初回起動時にLinuxユーザーを作成する。

```powershell
wsl -d Ubuntu-24.04
```

以降のコマンドは、特記のない限りWSLの一般ユーザーで実行する。

```sh
cat /etc/os-release
uname -m
```

本手順の基準は `x86_64`。ARM64ホストは未検証。

## 3. ビルドツールのインストール

```sh
sudo apt-get update
sudo apt-get install -y --no-install-recommends \
	ca-certificates git build-essential cmake ninja-build python3 util-linux \
	gcc-arm-none-eabi libnewlib-arm-none-eabi \
	libstdc++-arm-none-eabi-newlib
```

`libstdc++-arm-none-eabi-newlib` はサイズが大きいが、C++ファームウェアのリンクに必要となるため導入する。UbuntuでARMパッケージが見つからない場合はuniverseリポジトリの有効状態を確認する。

```sh
git --version
cmake --version
ninja --version
python3 --version
g++ --version
arm-none-eabi-gcc --version
arm-none-eabi-g++ --version
```

余裕を持って数GB以上の空き領域を用意する。全構成の生成、上流ソース、ブラウザ試験を含める場合は10～20GB程度を確保することを推奨する（実測値ではない）。

## 4. KeyCoreと固定上流依存の取得

```sh
mkdir -p ~/work
cd ~/work
if [ ! -e keycore ]; then
	git clone https://github.com/hatolife/keycore.git
fi
cd keycore &&
git rev-parse HEAD &&
sh scripts/fetch-upstream.sh
```

既に取得済みの場合はcloneを省略し、既存リポジトリに移動する。SSHを設定済みなら `git@github.com:hatolife/keycore.git` でもよい。特定のソース状態を再現する場合は、作業ツリーを確認したうえで対象コミットを別worktreeなどにチェックアウトする。

`fetch-upstream.sh` は `scripts/upstream-lock.sh` に記載されたコミットを取得し、サブモジュール・依存関係を照合する。既存の異なるコミットや変更済みの上流作業ツリーはエラーとして拒否する。最新版へ任意に更新しないこと。

| 依存 | 配置先（リポジトリルートからの相対パス） | 確認対象のコミット |
| --- | --- | --- |
| Pico Fido | `third_party/local/pico-fido` | `6ffcb811` |
| Pico Keys SDK | `third_party/local/pico-fido/pico-keys-sdk` | `7c5f4d9b` |
| Pico SDK | `third_party/local/pico-sdk` | `bddd20f9` |
| picotool | `third_party/local/picotool` | `de8ae5ac` |
| Mbed TLS | Pico Keys SDK内の `third-party/mbedtls` | `068ff080` |
| TinyCBOR | Pico Keys SDK内の `third-party/tinycbor` | `c0aad2fb` |
| TinyUSB | Pico SDK内の `lib/tinyusb` | `86ad6e56` |
| lwIP | Pico SDK内の `lib/lwip` | `0a0452b2`（固定定義） |

表は確認時点の短縮SHA。正式な固定値はチェックアウト中の `scripts/upstream-lock.sh` を参照する。

## 5. ホスト用ビルドツールの構築

### 5.1 picotool

CIと同じように固定上流から構築し、リポジトリ内にインストールする。システム全体へのインストールは不要。

```sh
cd ~/work/keycore
cmake -S third_party/local/picotool -B build/picotool -G Ninja \
	-DPICO_SDK_PATH="$PWD/third_party/local/pico-sdk" \
	-DPICOTOOL_NO_LIBUSB=ON \
	-DCMAKE_INSTALL_PREFIX="$PWD/build/picotool-install" \
	-DCMAKE_POLICY_VERSION_MINIMUM=3.5 &&
cmake --build build/picotool &&
cmake --install build/picotool &&
build/picotool-install/bin/picotool version
```

`PICOTOOL_NO_LIBUSB=ON` は生成専用の構成であり、picotool経由の実機USBアクセスは対象外。

Ubuntu 26.04のCMake 4系では、Pico SDK内の旧Mbed TLSが要求するCMake 3.5未満のポリシー互換性が廃止されている。`CMAKE_POLICY_VERSION_MINIMUM=3.5` により上流を改変せず構成する。CMake 3系ではこの変数は不要（未使用変数の警告が出る場合がある）。

### 5.2 pioasm

Pico SDK 2.1.1のpioasmはGCC 15系で `uint8_t` / `uint16_t` の宣言不足によりコンパイルに失敗する。ARM GCCの問題ではない。上流ファイルに直接includeを追加すると固定ソースの検査に失敗するため、ホストツールのみ `-include cstdint` を付けて単独構築・インストールする。古いGCCでも使用できる方法である。

```sh
cd ~/work/keycore
cmake -S third_party/local/pico-sdk/tools/pioasm -B build/pioasm -G Ninja \
	-DCMAKE_BUILD_TYPE=Release \
	-DCMAKE_CXX_FLAGS="-include cstdint" \
	-DCMAKE_INSTALL_PREFIX="$PWD/build/pioasm-install" &&
cmake --build build/pioasm &&
cmake --install build/pioasm
```

```sh
ls -l build/pioasm-install/bin/pioasm
ls -l build/pioasm-install/lib/cmake/pioasm/
```

固定SDKの `find_package(pioasm)` がこのインストール済みCMakeパッケージを利用する。PATHだけではCMakeパッケージを検出できるとは限らないため、次の `CMAKE_PREFIX_PATH` も設定する。

### 5.3 ビルド環境変数

新しいWSLシェルを起動するたびに、ビルド前にリポジトリルートで設定する。

```sh
cd ~/work/keycore
export CMAKE_POLICY_VERSION_MINIMUM=3.5
export PICO_FIDO_DIR="$PWD/third_party/local/pico-fido"
export PICO_SDK_PATH="$PWD/third_party/local/pico-sdk"
export CMAKE_PREFIX_PATH="$PWD/build/picotool-install:$PWD/build/pioasm-install"
export PATH="$PWD/build/picotool-install/bin:$PWD/build/pioasm-install/bin:$PATH"
```

ほかのPicoプロジェクトへ影響しないよう、システム全体への環境変数登録は行わない。以下のビルドコマンドはこの設定済みシェルで実行する。

## 6. ファームウェア生成

### 6.1 Raspberry Pi Pico（RP2040）

```sh
sh scripts/build-auth.sh minimal &&
sh scripts/build-auth.sh integrated
```

| 構成 | 用途 | UF2 |
| --- | --- | --- |
| minimal | FIDO HID、OATH/OTP無効、物理承認強制 | `build/pico-minimal/pico_fido.uf2` |
| integrated | 認証とGPIO2/3/4の試験用キーボードHID | `build/pico-integrated/pico_fido.uf2` |
| baseline | 上流参照・比較専用 | `build/pico-baseline/pico_fido.uf2` |

比較用のbaselineが必要な場合のみ `sh scripts/build-auth.sh baseline` を実行する。物理承認省略の可能性があるため、実アカウントには使用しない。

### 6.2 Pico左右分割サンプル

```sh
cmake -S keycore/examples/pico-split -B build/pico-split -G Ninja \
	-DPICO_BOARD=pico -DCMAKE_BUILD_TYPE=Release
cmake --build build/pico-split
```

生成物: `build/pico-split/pico_split_master.uf2`、`build/pico-split/pico_split_slave.uf2`。

### 6.3 SS44（RP2040-Zero）通常版

```sh
KEYCORE_BOARD_DIR="$PWD/keyboards/ss44" \
KEYCORE_PICO_BOARD=waveshare_rp2040_zero \
sh scripts/build-auth.sh integrated

cmake --fresh -S keyboards/ss44/slave -B build/ss44-slave -G Ninja \
	-DPICO_BOARD=waveshare_rp2040_zero \
	-DKEYCORE_ROOT="$PWD/keycore" \
	-Dpioasm_DIR="$PWD/build/pioasm-install/lib/cmake/pioasm" \
	-DCMAKE_BUILD_TYPE=Release &&
cmake --build build/ss44-slave
```

| 対象 | UF2 |
| --- | --- |
| 左 master | `build/external-waveshare_rp2040_zero-integrated/pico_fido.uf2` |
| 右 slave | `build/ss44-slave/ss44_slave.uf2` |

PicoとRP2040-ZeroのUF2は混同しない。左右分割でv2を利用する場合は対応するslaveを使用する。

### 6.4 SS44予約領域版・左右v2版（任意）

```sh
KEYCORE_BOARD_DIR="$PWD/keyboards/ss44" \
KEYCORE_PICO_BOARD=waveshare_rp2040_zero \
KEYCORE_RESERVE_KEYMAP_FLASH=1 \
sh scripts/build-auth.sh integrated

KEYCORE_BOARD_DIR="$PWD/keyboards/ss44" \
KEYCORE_PICO_BOARD=waveshare_rp2040_zero \
KEYCORE_RESERVE_KEYMAP_FLASH=1 \
KEYCORE_SPLIT_RAW_EVIDENCE=1 \
sh scripts/build-auth.sh integrated
```

生成先は `build/external-waveshare_rp2040_zero-integrated-reserved/` と `build/external-waveshare_rp2040_zero-integrated-reserved-split-v2/`。

### 6.5 SS44 48KiB履歴・Tap Dance保存実験版（任意）

```sh
KEYCORE_BOARD_DIR="$PWD/keyboards/ss44" \
KEYCORE_PICO_BOARD=waveshare_rp2040_zero \
KEYCORE_RESERVE_KEYMAP_FLASH=1 \
KEYCORE_SPLIT_RAW_EVIDENCE=1 \
KEYCORE_EXTERNAL_RAM_CONFIG=1 \
KEYCORE_EXTERNAL_FLASH_RESTORE=1 \
KEYCORE_SS44_APPROVAL_SAVE_PREVIEW=1 \
KEYCORE_SS44_TAP_DANCE_PREVIEW=1 \
KEYCORE_SS44_HISTORY48_PREVIEW=1 \
sh scripts/build-auth.sh integrated
```

更新境界を検査する。

```sh
out=build/external-waveshare_rp2040_zero-integrated-reserved-split-v2-ram-restore-approval-save-tap-dance-history48
python3 scripts/reserve-keymap-flash.py verify-history48-update \
	"$out/pico_fido.uf2" "$out/history48-manifest.json"
sha256sum "$out/pico_fido.uf2"
```

この構成は実験版であり、更新境界検査は実機のFlash動作や認証情報保持を保証しない。

### 6.6 Manager NCM評価版（任意）

```sh
KEYCORE_ENTROPY_EXPERIMENTAL_ROSC=1 \
KEYCORE_MANAGER_NCM_PREVIEW=1 \
sh scripts/build-auth.sh integrated
```

生成先: `build/pico-integrated-entropy-evaluation-manager-ncm-preview/pico_fido.uf2`。隔離評価構成であり、配布・実アカウント利用を目的としない。

### 6.7 生成物の確認

```sh
find build -type f -name '*.uf2' -print
sha256sum build/pico-integrated/pico_fido.uf2
arm-none-eabi-size build/pico-integrated/pico_fido.elf
cat build/pico-integrated/size.json
cat build/pico-integrated/elf-size.json
cat build/pico-integrated/source-revisions.txt
```

`build-auth.sh` はファームウェアサイズ、ELF情報、ソースリビジョンも出力する。手動でUF2を取り出す際は対象構成とソースコミットを記録する。コンパイラ版等が異なる環境でSHA256が同一になるとは限らない。

## 7. ホスト試験

### 7.1 通常のC++試験

```sh
cmake -S . -B build/host -G Ninja -DBUILD_TESTING=ON
cmake --build build/host
ctest --test-dir build/host --output-on-failure --no-tests=error
python3 tests/test_prepare_firmware.py
```

SS44固有試験:

```sh
cmake -S keyboards/ss44 -B build/ss44-host -G Ninja
cmake --build build/ss44-host
ctest --test-dir build/ss44-host --output-on-failure --no-tests=error
```

### 7.2 まとめて回帰試験

```sh
sudo apt-get install -y clang nodejs gnupg python3-venv
sh scripts/test-local.sh host
sh scripts/test-local.sh sanitized
```

`sanitized` はGCC/ClangのASan・UBSan構成で試験する。Node.js、GnuPG、`PICO_FIDO_DIR` などの不足により一部がSKIPになるため、ログを確認する。OpenPGP.js連携試験には追加の `KEYCORE_OPENPGP_JS` が必要。ブラウザ試験は第8節。

### 7.3 上流認証基盤のホスト試験

```sh
sh scripts/test-auth-host.sh unit
sh scripts/test-auth-host.sh sanitized
```

完全エミュレーターもビルドする場合はTPM2-TSSを導入する。

```sh
sudo apt-get install -y libtss2-dev swtpm tpm2-tools pkg-config
sh scripts/test-auth-host.sh full
```

TPM依存の追加や配布版ごとのライブラリ差がある場合は `docs/ctap-host.md` を参照。`full` でもCTAP E2E試験と実機試験は自動実行されない。製品パッチ適用済みCTAP試験については同文書の隔離ステージ手順を使用し、通常の認証情報や実TPMを使用しない。

## 8. Web管理画面のブラウザ試験（任意）

確認対象の試験コードは `/usr/bin/chromium` を直接指定している。UbuntuではChromiumがSnapで提供され、通常の実行パスと異なる。ブラウザ試験のためだけにシステムの実行ファイルや試験コードを無断変更するより、Debian 13のWSL環境を使う方が簡単である。

PowerShellで必要に応じて追加する。

```powershell
wsl --install -d Debian
wsl -d Debian
```

`cat /etc/os-release` でDebian 13であることを確認する。第3～5節を同様に実行する（Debian側に別の作業ツリーを用意する）。

```sh
sudo apt-get update
sudo apt-get install -y clang nodejs gnupg python3-venv chromium
cd ~/work/keycore
python3 -m venv .venv
. .venv/bin/activate
python -m pip install playwright
/usr/bin/chromium --version
python3 tests/test_configurator.py
sh scripts/test-local.sh all
```

Playwrightの標準ブラウザダウンロードのみでは、固定パスを指定している現行テストを満たさない。試験中の `--no-sandbox` は既存テストの指定であり、一般ブラウジングには使用しない。`all` でもOpenPGP.jsパッケージ等の任意依存がなければSKIPが残る。完全なCTAP/USB/ARM試験とは別である。

## 9. Windows側へのUF2取り出し

一括ビルド後、WSLからWindowsのエクスプローラーで最後の集約先を開く。個別ビルドのみの場合は元のビルドディレクトリを指定する。

```sh
explorer.exe "$(wslpath -w "$(readlink -f build/uf2/latest)")"
```

またはWindowsのダウンロードディレクトリ等へ明示的にコピーする。

```sh
cp build/pico-integrated/pico_fido.uf2 \
	"/mnt/c/Users/<Windowsユーザー名>/Downloads/keycore-pico-integrated.uf2"
```

上の `<Windowsユーザー名>` は実際の名前に置き換え、必要に応じてパス全体を引用符で囲む。

実機書込みはビルドとは別工程とする。書込み前に対象機種・左右・Flashレイアウト・既存認証情報のバックアップ方針を確認する。PicoではBOOTSELを押しながらUSB接続し、Windows上のBOOTSELドライブに適切なUF2をコピーする。実機試験前の評価版を普段使用している認証器へ書き込まない。SS44のTRRSは通電中に挿抜しない。USBパススルーはWindowsからの書込みに不要である。

## 10. 更新・トラブルシューティング

| 現象 | 確認・対処 |
| --- | --- |
| `destination path ... already exists` | 既存KeyCoreを利用する。再clone不要。 |
| `Compatibility with CMake < 3.5` | `CMAKE_POLICY_VERSION_MINIMUM=3.5` を指定する（第5節）。 |
| pioasmの `uint8_t does not name a type` | pioasmを `-include cstdint` で単独ビルドし、CMakeパッケージを指定する（第5節）。 |
| `build.ninja` / `cmake_install.cmake` がない | 直前のCMake構成エラーを解消してから再実行する。 |
| `Missing tool` | 第3節のパッケージ・PATHを確認する。 |
| `Unexpected revision` / `Modified checkout` | 固定SHAと上流の変更を確認する。変更を退避し、別の新規作業ツリーで依存を取得する。強制リセットしない。 |
| picotoolが見つからない | 第5節のインストール先と `CMAKE_PREFIX_PATH` を確認する。 |
| Pico SDKが見つからない | `PICO_SDK_PATH` を確認する。 |
| ARM C++のリンクエラー | `libstdc++-arm-none-eabi-newlib` の導入とコンパイラ版を確認する。 |
| CMakeキャッシュに旧パスが残る | 旧ビルドを保持し、別の新規 `-B` ディレクトリで構成する。固定の出力先を使用するスクリプトの場合は旧ビルドを退避する。 |
| WSL上でビルドが遅い | `/mnt/c` で作業していないか確認する。並列数を抑える場合は `export CMAKE_BUILD_PARALLEL_LEVEL=4` 等を使用する。 |
| ホスト試験がSKIPになる | Node.js、GnuPG、Playwright、固定上流、OpenPGP.jsなどの不足をログから判断する。 |

更新時は `git status` を確認した後、必要に応じて `git pull --ff-only` を実行する。上流ロックが変更された場合は、既存の上流作業ツリーを強制変更せず、別ディレクトリで依存を再取得する。picotoolも固定コミットに変更があれば再構築する。

## 11. 構築完了条件

2026-12-06の利用者環境（Ubuntu 26.04 WSL、KeyCore `d79f7cbd2384029814005db0f44592e75df11568`）のログに基づく確認結果。

- [x] Git、CMake、Ninja、Python、ARM GCCが動作する。
- [x] 固定上流取得・検証が完了する。
- [x] picotoolによるUF2生成と、pioasm単独構築・インストールが成功する。
- [x] Pico minimal / integratedのUF2が生成される。
- [x] SS44 master / slaveのUF2が生成される。
- [x] 基本4構成のSHA-256を算出する。
- [ ] CTestの通常ホスト試験が成功する。
- [ ] 追加構成・ブラウザ・CTAP試験を実行する。
- [ ] 新規一括スクリプトを実WSL環境で実行する。

ホストGCC 15.2.0、ARM GCC 14.2.1、Python 3.14.4。CMakeは4系（詳細版番号未提示）。

| 構成 | Flashロードイメージ | ELF RAM割当 | UF2ファイル |
| --- | ---: | ---: | ---: |
| Pico minimal | 443.5 KiB | 86.8 KiB | 887 KiB |
| Pico integrated | 450.0 KiB | 88.9 KiB | 900 KiB |
| SS44 master | 473.0 KiB | 94.8 KiB | 946 KiB |
| SS44 slave | 未集計 | 未集計 | 生成成功 |

SHA-256（上記実ビルドの記録。別環境で一致することを要求するものではない）:

```text
4e4ea384d2e4455955d41d3920db6e6dd38f1a0c20087a3e88d315f958b424b4  build/pico-minimal/pico_fido.uf2
c51aa4ef043af24ae51fb22acd2c38851c155fc76fb01be821f3e86ff6491f71  build/pico-integrated/pico_fido.uf2
f4891f031040ed1f69601ec613e283cc5abc6ff73d6b1781ca948ea1410b40f4  build/external-waveshare_rp2040_zero-integrated/pico_fido.uf2
aa2d064a44b091e0384011856f1c84f097c2131955a3a4a26dcfe4f8b051b7f4  build/ss44-slave/ss44_slave.uf2
```

RAMはELFセクション割当量であり実行時の最大消費量ではない。基本4構成の生成成功は製品の完成、認証の安全性、実機での動作を保証しない。追加構成およびホスト・USB実機試験は今回未実施。

## 12. 参照

- [固定SDKのpioasm CMake定義](https://github.com/raspberrypi/pico-sdk/blob/bddd20f928ce76142793bef434d4f75f4af6e433/tools/pioasm/CMakeLists.txt)
- [固定SDKのホストツール検出](https://github.com/raspberrypi/pico-sdk/blob/bddd20f928ce76142793bef434d4f75f4af6e433/tools/CMakeLists.txt)

- [KeyCore README](https://github.com/hatolife/keycore/blob/d79f7cbd2384029814005db0f44592e75df11568/README.md)
- [固定上流定義](https://github.com/hatolife/keycore/blob/d79f7cbd2384029814005db0f44592e75df11568/scripts/upstream-lock.sh)
- [Pico UF2 CI](https://github.com/hatolife/keycore/blob/d79f7cbd2384029814005db0f44592e75df11568/.github/workflows/build-uf2.yml)
- [SS44 UF2 CI](https://github.com/hatolife/keycore/blob/d79f7cbd2384029814005db0f44592e75df11568/.github/workflows/build-ss44-uf2.yml)
- [SS44 48KiB CI](https://github.com/hatolife/keycore/blob/d79f7cbd2384029814005db0f44592e75df11568/.github/workflows/build-ss44-history48.yml)
- [Manager NCM CI](https://github.com/hatolife/keycore/blob/d79f7cbd2384029814005db0f44592e75df11568/.github/workflows/build-manager-ncm-preview.yml)
- [SS44 README](https://github.com/hatolife/keycore/blob/d79f7cbd2384029814005db0f44592e75df11568/keyboards/ss44/README.md)
- [CTAPホスト試験](https://github.com/hatolife/keycore/blob/d79f7cbd2384029814005db0f44592e75df11568/docs/ctap-host.md)
- [Microsoft WSLインストール](https://learn.microsoft.com/ja-jp/windows/wsl/install)
- [Microsoft WSL開発環境](https://learn.microsoft.com/en-us/windows/wsl/setup/environment)
- [Debian 13 Chromium](https://packages.debian.org/trixie/chromium)
- [Ubuntu Chromiumパッケージ](https://packages.ubuntu.com/ja/chromium-browser)

## SS44初期統合版（左右共通）

依存準備済みの作業ツリーで `sh scripts/build-ss44-initial.sh` を実行する。`build-wsl.sh all` にも含まれる。出力は `build/external-waveshare_rp2040_zero-integrated-unified-reserved-split-v2-ram-restore-approval-save-operation-tap-dance-history48-local-presence-manager-ncm/pico_fido.uf2`。左右とも同じUF2、USBは物理左側のみ。試験用構成であり、実機未検証の間は実アカウントや既存保存データを使用しない。通常の固定役割版は比較用として残す。

## Pico通常物理キー承認評価版

`sh scripts/build-wsl.sh all` はGPIO4の長押し・解放で承認する独立評価構成も生成し、`build/uf2/latest/keycore-pico-local-presence-evaluation.uf2` に集約する。`basic` の既定BOOTSEL構成は変えない。呼び出し元の承認評価・スタック/RAM計測用環境変数をリセットする。実際のARM生成・実機試験は未実施。

## Manager実ブラウザHTTP試験の個別再実行

`test-local.sh all` は従来どおり模擬fetchと実ブラウザOriginの両方を要求する。Originだけを再検証する場合は、ホスト試験のビルド済み実行ファイルを使用し、次のように実行する。

```sh
python3 tests/test_manager_http_ui.py build/test-clang-asan/keycore_manager_http_ui_tests --case origin
```

`--case mock` は模擬fetchの7件だけを診断する。全体合格の代用ではない。HTTPが管理者ポリシーで拒否される環境では、ポリシーを変更せず、Origin試験を実行できる開発環境で確認する。`KEYCORE_OPENPGP_JS` は固定配布物の `package/dist/openpgp.min.js` を指定し、Node向けCJSは指定しない。

### 2026-12-08 Linux一括実ARM生成成功

[run 47963316869](https://github.com/hatolife/keycore/actions/runs/47963316869) はUbuntu 24.04上で `sh scripts/build-wsl.sh --install-deps --jobs 2 all` を実行し成功。生成commit `14eac31b2cb38e95e8eee324700a653f61563512`（main `f7f68d73ab7d3b7d4339a46d14f993b802bd1570`）。[artifact 16124264619](https://github.com/hatolife/keycore/actions/runs/47963316869/artifacts/16124264619)、ZIP SHA256 `bd69bb1272c34157d140e814cc23068d83446c19ae55a3dd158346044e4899ef`。

取得後、13/13 UF2のSHA256、RP2040 family ID、各ブロックのマジック・連続番号・総数、生成元パス13件、コミットと空のworktree-statusを照合した。予約領域検査はreserved 1865、split-v2 1865、history48 2257、initial-unified 2912ブロックPASS。生成専用workflowでホスト試験は実施していない。既存のbasic5/all13模擬試験と利用者のWSL基本4構成の手動生成実績を維持する。

これで一括スクリプトのLinux実ビルド・集約経路は検証済み。Ubuntu 26.04 WSLでの一括実行は未実施であり、環境固有の受入のみ残る。実機試験や評価版の製品有効化を意味しない。

## 初期実装の残る環境受入を一括記録する

依存を準備したWSLの作業ツリーで `sh scripts/check-initial-environment.sh all` を実行する。Managerのブラウザ生成Origin試験だけなら `origin`、WSLのbasic/all実ビルドだけなら `wsl` を指定する。既存の依存導入手順に従うこと。自動で依存導入・git pull・実機書込みは行わない。

結果は `build/initial-acceptance.XXXXXX/results.tsv` と同じディレクトリのログ・revision・worktree状態・UF2照合結果に保存する。PASSは選択した環境試験のみの合格。FAIL/BLOCKEDを一件でも含む場合は終了コード1。WSL以外ではWSL項目をBLOCKEDとする。Origin失敗時もWSL試験を継続するが、basic失敗時はallをBLOCKEDにする。既存のlatestを使い回さず、5/13件と全UF2のSHA256を確認する。実機の合否は0064で別管理する。ログを共有する際は作業ツリー状態等を確認する。

## 2026-12-08 受入担当変更

実WSL一括生成結果は[0103](../issue/0103-wsl-acceptance.md)、実ブラウザOrigin・最終回帰は[0102](../issue/0102-final-regression.md)へ記録する。0087/0022は移管により管理上完了。コマンド・期待値・既存の未検証条件は維持する。

## 2026-12-08 現行のM3残作業・M4管理区分

2026-12-08 所属再整理（利用者指示）: 0102〜0110の9件はM4からM3残作業に変更し、新親0112で管理する。初期実機受入は0104、M4追加実機評価は0113、最終回帰は0102、WSL受入は0103。M1/M2旧票は完了のまま、M3は親1件と引継ぎ9件が未完了。過去のM4移管記録は履歴であり現行の所属ではない。実際の合否・技術的な依存条件は変更しない。
