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

## ローカル試験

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
