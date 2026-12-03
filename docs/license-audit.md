# 上流依存・ライセンス監査（0002）

状態: 監査中。公式UF2の再配布を許可する文書ではない。

## 固定版の取得依存

主要7コミットは [upstream-lock.sh](../scripts/upstream-lock.sh) を正本とする。2026-12-03に各固定版の再帰GitツリーをGitHub連携で確認した。以下はトップレベルまたは指定ファイルの条件であり、個別ソースの条件を上書きしない。

| 依存 | 条件・例外 | 初期RP2040での扱い |
|---|---|---|
| Pico Fido | AGPL-3.0 LICENSE、GPL表記ファイルあり | 認証本体 |
| Pico Keys SDK | AGPL-3.0 LICENSE、GPL表記ファイルあり | 認証本体 |
| Pico SDK | BSD-3-Clause、pico_printf MIT、CMSIS等に別条件 | 基盤。個別ファイル要確認 |
| picotool | BSD-3-Clause、clipp・nlohmann_json MIT、CMakeスクリプト別表示 | ビルド時ツール、UF2内容と区別 |
| Mbed TLS | Apache-2.0 OR GPL-2.0-or-later | 認証暗号。個別条件要確認 |
| TinyCBOR | MIT | 認証CBOR |
| TinyUSB | MIT、SEGGER RTT・fatfs・Espressif関連に別LICENSE | USB。使用ファイル要確認 |

### 追加gitlink

Pico SDK固定版の .gitmodules とGitツリー、Mbed TLS frameworkのgitlinkを照合。

| パス・取得元 | コミット | 条件 |
|---|---|---|
| pico-sdk/lib/btstack (bluekitchen/btstack) | 501e6d2b86e6c92bfb9c390bcf55709938e25ac1 | LICENSEに非商用制限。使用・再配布対象から除外する方針 |
| pico-sdk/lib/cyw43-driver (georgerobotics/cyw43-driver) | c1075d4bc440422cf2b2fd12c64a1f53f77660ee | LICENSE非商用、LICENSE.RPはRaspberry Pi製半導体限定 |
| pico-sdk/lib/lwip (lwip-tcpip/lwip) | 0a0452b2c39bdd91e252aef045c115f88f6ca773 | COPYINGはBSD-3-Clause |
| pico-sdk/lib/mbedtls (Mbed-TLS/mbedtls) | 5a764e5555c64337ed17444410269ff21cb617b1 | Apache-2.0 OR GPL-2.0-or-later。認証用固定版とは別 |
| pico-sdk/lib/tinyusb (hathach/tinyusb) | 86ad6e56c1700e85f1c5678607a762cfe3aa2f47 | MIT、個別例外あり |
| 認証用mbedtls/framework (Mbed-TLS/mbedtls-framework) | dde0c4a0e448a0552f18817dcea633bb851fd288 | Apache-2.0 OR GPL-2.0-or-later |

取得済みの全ソースが製品にリンクされるわけではない。非無線RP2040の選択だけで未使用を断定せず、ビルド証拠で確認する。Pico SDKの全サブモジュールを含む無選別なソースアーカイブの再配布は避ける。

### SS44と独自部分

移管元 hatolife/ss44 keycore-preview 5e5829116b78734698ccb1a41c78143eaec07e7c の firmware/keycore/（0051で37ファイルのblobとmode照合済み）。keyboards/ss44/default_keymap.hpp の Copyright 2026 SS44 contributors、SPDX GPL-2.0-or-later を保持。既存Vial版・基板は移管対象外。権利確認が完了した独自部分はMITとする0062の方針を維持するが、由来未確認のコードと上流変更を一律MITとしない。Git著者情報だけでは権利帰属を確定できない。

## 再現性と配布前の確認手順

1. 固定版をクリーンな環境で取得する。scripts/fetch-upstream.sh が全固定版および再帰サブモジュールを検査する。未追跡マーカーは許容されるため、正式検証は新規作業ツリーを使う。
2. READMEと各生成workflowに従いPico baseline/minimal/integrated、SS44 master/slaveなど配布予定構成を生成する。ARM GCC、CMake、Ninja、picotoolの実体・バージョンとOS・パッケージ版、KeyCoreコミット、フラグを記録する。現状ツールチェーン未固定のためビット同一は保証しない。
3. build-auth.sh が出力する source-revisions.txt、compile_commands.json、ninja-deps.txt、ninja-commands.txt からコンパイル対象・インクルード・リンク入力を照合する。別のslave/split構成も同等の情報を取得する。生成物や静的ライブラリ内部、生成ヘッダーは別途追跡する。
4. 使用ファイルすべてのSPDX・著作権・個別条件を監査し、上流のLICENSE/NOTICE等を保全する。非商用・用途制限依存が混入していないことを確認する。AGPL/GPLの適用範囲・版の互換性は最終構成ごとに確認する。SS44のGPL-2.0-or-laterはGPL-3.0選択肢を含むが、これだけで全体の互換性を確定しない。
5. 配布するUF2と一対一に対応するKeyCoreコミット、上流固定ソース、変更済みソースまたは適用スクリプト、構成・ビルド・インストール手順、ライセンス・著作権表示、UF2 SHA256を整備する。ライセンスの要求を満たす対応ソースを受領者へ提供する。必要な場合はインストール情報も用意する。
6. 公式配布はサンプル向けのみ。Fork先では利用者が変更したソース・構成に対して同じ確認を実施する。未監査の試作品は公式配布しない。

## 残件

実ソース全ファイルの条件確認、独自部分の権利帰属の確認とLICENSE適用、全配布構成での実際のリンク対象・対応ソースの確認、固定ツールチェーンによる独立再生成。0002は作業中を維持する。


## 実ソース取得・照合（2026-12-03）

GitHub連携で [run 47014790332](https://github.com/hatolife/keycore/actions/runs/47014790332) の公開上流ソースartifact 15676118885を取得した。ZIP SHA256: `37f0fdac458fdacb09df0a1b8457255c411617841bc75818377886380cb34945`。内側tar.gz SHA256: `f51a384490a75cc5d662535129f8e9e0b4ac01f82c8662cd2c9b672bd549250e`。両方一致、安全に展開。各Gitツリーをファイル内容・実行属性・gitlinkから再計算（未追跡依存ディレクトリおよび依存マーカーのみ除外）し、GitHub連携で取得した固定コミットのツリーSHAと一致した。

| リポジトリ | tree SHA |
|---|---|
| Pico Fido | 0cd5b62844b05145f851dff0f6845f6c46c31c9d |
| Pico Keys SDK | a543412d9d98d47242d7ebb451afd15881569614 |
| Mbed TLS | 3a13c7bc778b6cb79a839bab2dfe5b01883f32ca |
| Mbed TLS framework | 50e13842aeec74b4164df86fdfcfe4827aff6b13 |
| TinyCBOR | a4720202b3cf8769b4d7cfaaacdcced89f19e2d4 |

認証側のソース・ビルドスクリプト候補を計935ファイル機械的に走査（Fido 85、Keys SDK 122、Mbed TLS 514、framework 183、TinyCBOR 31）。Fido/SDKの本体は主にAGPL-3.0（version 3）、上位CMakeLists等はGPL-3.0、SDKのtusb_config.hはHa ThachのMIT、mbedtls_config.hはApache-2.0、lwipopts.hはBSD表記。vault.h等に個別のライセンスヘッダーなし。Mbed TLSにEverest等別表示の第三者コードを含む。機械的候補分類は個別の権利確定または全リンク対象確認とは区別する。

KeyCore公開ソース（1eb32285fa75b8faabf6e899d2657503ca05dd2d、run 47013090889、artifact 15675712508）のZIP/内側tar照合後、294ファイルを確認し、明示的な著作権・SPDX表示はSS44既定配列に存在することを確認。SS44の元Vial配列のGPL-2.0-or-later表記と照合した。KeyCoreのコミット履歴とSS44移管元の該当ディレクトリ履歴では著者はhatolife。0062の委任決定に基づき独自著作部分のMIT文書と例外を追加した。履歴情報のみで第三者の権利を確定しない。

実機不要の再生成と監査資料収集は専用ブランチ audit-0002-source で実行。公開依存の調査用ソース、コンパイルDB等のみをartifactにし、UF2自体はアップロードしない。実際の生成結果と最終構成別ライセンス判断は別途記録する。
