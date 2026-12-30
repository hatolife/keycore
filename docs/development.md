# ビルドと試験

KeyCoreの開発者向けに、個別構成のビルド、ローカル試験、GitHub Actionsでの生成方法をまとめます。初めてビルドする場合は[WSLビルド環境構築手順](build-wsl.md)の一括ビルドを使ってください。

コマンドはすべてリポジトリのルートで実行します。

## 一括ビルド

```sh
sh scripts/build-wsl.sh
```

| 引数 | 生成内容 |
|---|---|
| なし、`basic` | Picoの`minimal`と`integrated`、SS44の左右共通版と比較用の左右別版 |
| `setup` | 固定した上流ソースとホストツールの準備のみ |
| `all` | `basic`に実験・評価構成を追加 |
| `m4` | SS44のM4評価版のみ |

依存パッケージも導入する場合は`--install-deps`を付けます。

## Picoの個別ビルド

ARM GCC、CMake、Ninja、picotool 2.1.1が必要です。上流の採用コミットは[upstream-lock.sh](../scripts/upstream-lock.sh)で固定しています。picotoolがない場合は、先に`sh scripts/build-wsl.sh setup`を実行すると`build/picotool-install/`に構築されます。

```sh
sh scripts/fetch-upstream.sh
export CMAKE_PREFIX_PATH="$PWD/build/picotool-install"
export PICO_FIDO_DIR="$PWD/third_party/local/pico-fido"
export PICO_SDK_PATH="$PWD/third_party/local/pico-sdk"
sh scripts/build-auth.sh minimal
sh scripts/build-auth.sh integrated
```

| 構成 | 内容 |
|---|---|
| `minimal` | FIDO HIDのみ。OATH/OTPは無効で、物理承認を強制する |
| `integrated` | `minimal`にGPIO2/3/4の3キー、Keyboard HID、設定HIDを追加する |
| `baseline` | 上流との比較専用。物理承認が省略される可能性があるため、認証器として使用しない |

`integrated`の認証承認にはBOOTSELを使います。設定許可はGP5ですが、通常版の設定HIDは読取り専用です。詳細は[設定プロトコル](configuration.md)を参照してください。

SS44の構成は[SS44の説明](../keyboards/ss44/README.md)、独自ボードは[外部ボードへの統合](external-board.md)にあります。

## Pico 2の隔離評価版

**4 MiBのRaspberry Pi Pico 2専用です。試験用の空の基板と使い捨ての認証情報だけを使用してください。** 起動時にFlashを初期化する可能性があります。RP2040、Pico 2 W、16 MiBのRP2350ss、SSS44には使用しないでください。

```sh
sh scripts/build-wsl.sh setup
sh scripts/build-pico2.sh minimal
sh scripts/build-pico2.sh integrated
```

[固定依存](../scripts/upstream-lock.sh)のGitリビジョンとファイルツリーを確認し、各回の作業コピーだけを変更します。Pico SDKとpicotoolは2.1.1です。通常の一括生成や配布ディレクトリには含めません。コマンド末尾に表示する `build/pico2-構成名.ランダム値/verified/` にELF、UF2、`report.json`、`firmware.nm`、`stack-usage.json`、`evaluation.txt`、`SHA256SUMS` をまとめます。そのディレクトリで `sha256sum -c SHA256SUMS` を実行できます。再現には同じソース、ツールと `evaluation.txt` の `SOURCE_DATE_EPOCH` を使います。既定値はkeycoreまたはscriptsを変更した直近コミットの時刻です。

| 構成 | 評価する動作 |
|---|---|
| `minimal` | FIDO HID、PIN、要求後のBOOTSELの押下・解放 |
| `integrated` | 上記とGP2 / GP3 / GP4の3キー、Keyboard HID、読取り専用の設定HID。ボードIDは `0x50494332`。設定入力GP5を認証承認には使わない |

同じファイル名でも用途を区別します。現在の評価版は `picotool info -a pico_fido.uf2` の `name` がそれぞれ `keycore_pico2_minimal`、`keycore_pico2_integrated` です。旧版の共通名 `pico_fido` は[署名付き更新のオフライン試験](rp2350-security.md#同じ基板での用途の区別)で拒否します。

Picoの3キー例と同じく、各スイッチはGPIOとGNDの間に接続します。BOOTSELの読取り中はもう一方のコアを停止し、排他を取得できなければ承認を取り消します。通常入力、承認要求、設定通信の同時動作は[0121](../issue/0121-m5-hardware-acceptance.md)で検証します。

### 保存領域と安全上の制限

- ファームウェアはFlash先頭1 MiB、Bindingは `[0x100000,0x102000)`、認証データは `[0x102000,0x3fe000)` です。アドレスはFlash先頭からのバイト数です。起動時に容量またはROMの区画読出しが一致しなければ停止します。データの書込み・消去範囲は受付時とFlash操作直前に検査します。
- [RP2350 DatasheetのRP2350-E10](https://datasheets.raspberrypi.com/rp2350/rp2350-datasheet.pdf)に対応するため、先頭の特殊UF2ブロックだけを `0x103fff00` に置きます。A2で末尾セクタが書き換わる可能性があり、末尾8 KiBはデータ領域外です。通常ブロックはArm Secureファミリー、順序、長さ、1 MiB上限、ELFの全ロード内容と照合します。
- 上流でOTPアプリを切っても実行される鍵書込み・移行・ロック処理と、外部からSecure Bootを設定するコマンドを除外しました。OTP鍵がないため個体番号由来の上流試験経路に秘密の保護はありません。無署名で、デバッグ制限やNon-secure側との分離もありません。`ARM Secure` はイメージの実行状態です。S5の成立、TRNGの強度、Secure Bootの有効化やUSB動作を保証しません。
- 乱数は[0030](../issue/0030-entropy.md)の専用TRNGと共通CTR_DRBGを使用します。メモリ検査は[0050](../issue/0050-runtime-memory.md)を参照してください。実行時の最大使用量や割込みの余裕は未測定です。

Pico 2の試験版のUSB申告はバス給電100 mA、リモートウェイクなしです。起動・列挙前・通常時・サスペンドの実消費電流は未測定です。

## SSS44とFG16の試験版

16 MiBのFG16には[左右の入力試験](sss44-input.md)と[左の認証・左右入力の統合試験](sss44-auth.md)があります。Pico 2用の画像とは別に生成・検査します。書込みは全長の試験専用個体に限ります。

## ローカル試験

[独立アンカーの追加試験](independent-anchor.md#再現)では、試験用SQLiteと模擬Flashの中断、競合、応答消失を検査します。

試験はGitHub Actionsではなく、ローカル環境で実行します。

### 共通ホスト試験

```sh
cmake -S . -B build/host -G Ninja
cmake --build build/host
ctest --test-dir build/host --output-on-failure
python3 tests/test_prepare_firmware.py
```

ルートのCMakeは共通ホスト試験用です。共通実装だけを直接利用する場合は`keycore/`を指定します。

### 回帰試験の一括実行

```sh
sh scripts/test-local.sh all
```

| 引数 | 内容 |
|---|---|
| なし、`host` | 通常のホスト試験 |
| `sanitized` | GCCとClangのASan/UBSanによる試験。ブラウザ試験は含まない |
| `all` | `sanitized`にChromiumとPlaywrightのブラウザ試験を追加 |

### 上流認証の試験

上流ソースの取得後に実行します。`PICO_FIDO_DIR`の設定が必要です。

```sh
sh scripts/test-auth-host.sh unit
```

`unit`と`sanitized`はTPM2-TSSがなくても実行できます。`full`は完全なエミュレーターもビルドするため、TPM2-TSSの開発用ライブラリが必要です。

どのモードもCTAPの通信試験は含みません。手順は[CTAP2ホスト試験](ctap-host.md)を参照してください。

## GitHub Actionsでの生成

GitHub Actionsは、UF2と試験用ソースアーカイブの生成だけに使います。通常の`main`へのpushやPull Requestでは起動しません。起動方法は2つあります。

- Actionsの画面から手動で実行する。Pico用は[Build Pico 1 UF2](https://github.com/hatolife/keycore/actions/workflows/build-uf2.yml)です。
- `artifact-build`ブランチで、対象ワークフローに対応する`.ci/*-request.txt`を変更する。ほかの要求ファイルは変更しません。

Pico用の成果物は7日間保存されます。生成物は評価用で、公式配布ではありません。

## 作業の進め方

ブランチ運用、チケット、コミットの規則は[開発規約](../AGENTS.md)、作業の一覧は[チケット一覧](../issue/README.md)にあります。
