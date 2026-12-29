# KeyCore

**どこにいても、自分の環境を。**

KeyCoreは、自作キーボードにハードウェアセキュリティキーと管理機能を統合するファームウェアフレームワークです。使い慣れたキー配列と自分の認証情報を、1台のキーボードで持ち運べることを目指しています。

> [!WARNING]
> 開発中です。公式バイナリは配布していません。主な認証手段としては使用せず、試験専用の基板と認証情報で試してください。

## 特徴

- **Keyboard**: レイヤー、Mod Tap、Layer Tap、Tap Dance、左右分割などを、必要なモジュールだけ選んで組み込めます。
- **Authentication**: [Pico Fido](docs/upstream.md)を基盤に、FIDO2/U2F、PIN、物理操作による承認を提供します。
- **Management**: キーボード本体が配信するWeb画面から、キーマップなどを管理できるようにします。Vial設定の移行にも対応を進めています。

背景と設計思想は[全体構想](docs/README.md)で説明しています。

## 現在の状況

| 機能 | 状態 |
|---|---|
| PicoでのFIDO2登録・認証、PIN | 基本動作を実機確認済み。U2Fと、再接続後の資格情報保持は未確認 |
| Picoでのキー入力、Mod Tap、Layer Tap | 基本動作を実機確認済み |
| Picoでの設定読取り（WebHID）、本体配信のManager | 基本動作を実機確認済み。設定の書込みと保存は未確認 |
| SS44の全キー入力、左右分割、Tap Dance、設定変更 | 実装済み・実機未確認 |
| TOTP/HOTP、パスキー管理、暗号化バックアップ | 開発中・評価用 |
| RP2350のSecure BootやTrustZoneを使う保護 | 計画 |

作業ごとの進捗は[チケット一覧](issue/README.md)、今後の計画は[ロードマップ](docs/roadmap.md)を参照してください。

## 対応ハードウェア

| ハードウェア | MCU | 位置づけ |
|---|---|---|
| Raspberry Pi Pico | RP2040 | 基本動作の確認用 |
| [Raspberry Pi Pico 2](docs/development.md#pico-2の隔離評価版) | RP2350 | 認証単体・3キー統合版をArm向けに生成。実機未確認、試験データ限定 |
| [SS44](keyboards/ss44/README.md) | RP2040-Zero | 44キー左右分割の参照実装 |
| [SSS44](hardware/sss44/README.md)、[SS44U](hardware/ss44u/README.md) | RP2350 | 設計中の新しいキーボード |
| [RP2350ss](hardware/rp2350ss/README.md) | RP2350 | 設計中の小型MCUモジュール |

## はじめかた

Windows 11のWSL 2（Ubuntu 24.04 LTS）で、依存パッケージの導入からUF2の生成までを一括で行えます。

```sh
git clone https://github.com/hatolife/keycore.git ~/work/keycore
cd ~/work/keycore
sh scripts/build-wsl.sh --install-deps
```

`--install-deps`はsudoで依存パッケージを導入します。2回目以降は不要です。生成したUF2は`build/uf2/latest/`に集まります。

| 最初に使うUF2 | 内容 |
|---|---|
| `keycore-pico-minimal.uf2` | Pico用。認証機能のみ |
| `keycore-pico-integrated.uf2` | Pico用。認証と3キーのキーボード |
| `keycore-ss44-unified.uf2` | SS44用。左右共通 |

WSLの準備や失敗時の対処は[WSLビルド環境構築手順](docs/build-wsl.md)、書込みと動作確認は[Picoの実機試験手順](issue/0005-pico-hardware-test.md)と[初期構成の受入手順](docs/initial-hardware-acceptance.md)を参照してください。

## 自分のキーボードで使う

本家の`keyboards/`はサンプル専用で、個別のキーボードは受け付けていません。リポジトリをForkして、自分の`keyboards/<キーボード名>/`で管理してください。本家への登録は不要です。

1. [SS44](keyboards/ss44/)を参考に、キー数、配置、GPIOをボード定義として書きます。
2. `keycore-board.cmake`で、使うモジュールとボードのコードをつなぎます。
3. `KEYCORE_BOARD_DIR`にボードのディレクトリを指定してビルドします。

必要な関数とビルド方法は[外部ボードへの統合](docs/external-board.md)、選べるモジュールは[モジュールの使用方法](docs/modules.md)にあります。既存のCMakeプロジェクトから`add_subdirectory()`で利用することもできます。

## セキュリティ

- 認証の承認には、認証要求の後に行われた新しい物理操作を使います。マクロ、キーマップ、設定通信では代替できない設計です。
- 設定変更の許可と、認証の承認を分離しています。
- 秘密情報はログに出しません。

**RP2040には限界があります。** Flashの物理的な読出しや、ファームウェアの改変を十分には防げません。段階ごとの目標と限界は[セキュリティ耐性の段階](docs/security-levels.md)にまとめています。

## リポジトリ構成

| ディレクトリ | 内容 |
|---|---|
| `keycore/` | 共通ファームウェア（認証、モジュール、プラットフォーム、Picoの例） |
| `keyboards/` | ボード定義のサンプル |
| `configurator/` | ブラウザで動く設定ツール |
| `tools/` | PC側の管理・変換ツール |
| `hardware/` | 基板と筐体の設計データ |
| `scripts/`、`tests/` | ビルドと試験 |
| `docs/`、`issue/` | 文書と作業チケット |

## ドキュメント

**使う**

- [設定ツール](configurator/README.md)
- [Vial設定の移行](docs/vial-import.md)

**ボードを作る**

- [外部ボードへの統合](docs/external-board.md)
- [モジュールの使用方法](docs/modules.md)
- [SS44の実装](keyboards/ss44/README.md)

**開発に参加する**

- [ビルドと試験](docs/development.md)
- [設計方針](docs/architecture.md)
- [上流実装](docs/upstream.md)
- [設定プロトコル](docs/configuration.md)
- [開発規約](AGENTS.md)

## ライセンス

KeyCoreの独自著作部分は[MIT](LICENSE)です。SS44の既定配列と上流由来のコードには、元のライセンスが適用されます。

統合したUF2にはAGPL-3.0やGPLのコードが含まれるため、**MIT単独では配布できません**。公式配布は、最終製品構成のライセンス確認が終わるまで保留しています。詳細は[適用範囲](NOTICE.md)、[依存監査](docs/license-audit.md)、[外部ライセンス本文](LICENSES/README.md)を参照してください。
