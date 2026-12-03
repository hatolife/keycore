# 採用する上流実装

初期候補は [Pico Fido v8.0](https://github.com/polhenarejos/pico-fido/releases/tag/v8.0) (2026-08-23 公開)。コミットは scripts/upstream-lock.sh に固定する。Pico Keys SDK は同版の gitlink を使用する。Pico SDK 2.1.1 は上流 workflows/autobuild.sh に合わせ、picotool も 2.1.1 とする。Mbed TLS v3.6.7 と TinyCBOR v0.6.1 は SDK の cmake/deps.cmake に従いコミット固定する。

## ビルド設定

- baseline: 上流標準の OATH/OTP 有効構成。
- minimal: ENABLE_OATH_APP=OFF / ENABLE_OTP_APP=OFF。上流 CMake では両方 OFF で CCID が無効になる。
- 両方とも Pico 1、EdDSA/PQC 無効。上流の C++17 は維持する。
- FIDO 8 の Vault 等は現時点で無効化・検証していない。minimal は完全な機能最小化を意味しない。
- ENABLE_EMULATION=ON の上流 CTest が存在する。Linux では TPM2-TSS などの依存関係を要する。ローカルで実行する。

## ライセンス

Pico Fido と Pico Keys SDK の LICENSE は AGPL-3.0。ソースのヘッダーには GPL-3.0 の表記もあり、配布前に個別ファイルと依存ライブラリを含めて確認する。0062で権利確認済み独自部分のMIT採用、上流条件維持、サンプルUF2配布・Fork先生成を方針決定した。実際のLICENSE適用・統合物の条件確定と公開リリースは0002の監査完了まで保留。上流ソースを KeyCore に転載せず、取得先とコミットを記録する。監査中の生成は試作確認に限定し、配布用artifactの公開・リリース配布はしない。

## 参照先

- [Pico Fido CMakeLists.txt](https://github.com/polhenarejos/pico-fido/blob/6ffcb81191c7f4e44337e0eaecc788ba6db03b75/CMakeLists.txt)
- [Pico Fido autobuild.sh](https://github.com/polhenarejos/pico-fido/blob/6ffcb81191c7f4e44337e0eaecc788ba6db03b75/workflows/autobuild.sh)
- [Pico Keys SDK deps.cmake](https://github.com/polhenarejos/pico-keys-sdk/blob/7c5f4d9b95d5c17531a45c74c673822242d4d376/cmake/deps.cmake)

## KeyCore試作の変更

minimal/integrated はステージングした上流ソースへ KeyCore の物理承認・USB構成変更を適用する。baseline は無変更比較版。FORCE_BUTTON_WAIT=ON、DEBUG_APDU=0 を指定。ホスト試験では独自処理のみ検証済み。上流全体の認証試験・ARMビルドは未実施。

## 依存ライセンスの追加確認

固定コミットの LICENSE / LICENSE.TXT を GitHub 連携で確認した。Pico SDK と picotool は BSD-3-Clause、Mbed TLS は Apache-2.0 OR GPL-2.0-or-later、TinyCBOR と Pico SDK gitlink の TinyUSB (86ad6e56c1700e85f1c5678607a762cfe3aa2f47) は MIT。実際にリンクされる全ファイルと上流 AGPL/GPL 表記差の確認は配布前に行う。専用ブランチ生成要求ではバイナリを公開保存しない。ツールチェーン・ランナーの版は完全固定していないためビット単位の再現性は未保証。

追加監査の依存ツリー、ライセンス例外、配布前の証拠収集手順は [依存監査](license-audit.md) を参照。固定版の再帰サブモジュール検査と認証ビルドのコンパイルDB・Ninja依存/コマンドの保存を追加した。

2026-12-03: 0002の固定版初期構成の監査・独立生成を完了。実ソース8ツリー・7構成リンクマップ・ランタイム通知・依存ライセンスを [監査記録](license-audit.md) に整理し、独自部分のMITと例外・原本ライセンスを整備した。最終製品構成の再確認と対応ソース提供は0022で追跡する。正式配布は最終確認まで保留。
