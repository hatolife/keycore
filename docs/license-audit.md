# 上流依存・ライセンス監査（0002）

状態: 0002（A02）の固定上流・初期構成監査完了。正式配布は0022の最終構成確認まで保留する。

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

## 追加監査着手時点の残件（履歴）

実ソースの条件確認、独自部分の権利帰属確認とLICENSE適用、リンク対象・対応ソースの確認、独立再生成。以下の完了記録で初期構成の確認結果を更新する。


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


## 初期構成の最終監査結果（2026-12-03）

### 生成・アーカイブの証跡

| run | 対象コミット | artifact | 結果 |
|---|---|---|---|
| [47050617775](https://github.com/hatolife/keycore/actions/runs/47050617775) | 9be308f351fd4664d28f647fec23e406ff75c309 | 15691988413 | 4構成成功 |
| [47050635419](https://github.com/hatolife/keycore/actions/runs/47050635419) | 6374ff6984ab8ea65434342799e8f4137e208e91 | 15693230706 | 同じ実装の4構成再生成成功 |
| [47051420539](https://github.com/hatolife/keycore/actions/runs/47051420539) | c7032b9812c6c6f9d54d143f7e31ff16ce493b50 | 15691424888 | 7構成・リンクマップ・ツールチェーン通知生成成功 |

すべてGitHub連携で取得しZIPのSHA256および内部tarのSHA256照合成功。ZIP SHA256は順に 8142598787002e6f4abfad161c4cd150534e82b6429a374e1406623f18e54331、80d7b5097155e07392e41127ca72aa4d86e8c7d2051bdbe9243c7c3fc9c8b634、e9639fd25e68088317ddde51d30118166c0cd52e090624634af25a6093b7a96f。Pico SDK 54bee77fbe25885f646ea83f5c16cb22f8e731f6、TinyUSB 5ec921cba2240a1001cf03bc7f40269bc3175ee7、picotool a74ce55bb6a3afd3c92833a77c46d69262e4564a のGitツリーも一致。認証側の5ツリーを含め8/8。SDKの未使用4 gitlinkは元コミット値で親ツリーを検証し、実ソースは監査アーカイブに含めない。再確認: `python3 scripts/verify-upstream-archive.py --fido <pico-fido> --sdk <pico-sdk> --picotool <picotool>`。ローカルのGit write-treeとの一致・改変検出・gitlink検査テスト1/1 PASS。再帰版検査の模擬GitテストもPASS。

2回の独立生成でビルド一時ディレクトリの名前を正規化すると、コンパイルコマンド全件・UF2サイズ情報・ELFサイズ情報は4/4一致。baselineのUF2 SHA256のみ一致、minimal/integrated/SS44は不一致。上流に __FILE__ を利用する箇所があり一時パスが影響し得るが原因確定はしていない。固定依存と構成による生成再現性を確認したのであって、ビット同一の再現ビルドではない。

### 実際のコンパイル・リンク入力

7 UF2（Pico baseline/minimal/integrated、SS44 master/slave、Pico split master/slave）について compile_commands、Ninja deps/commands とELF mapを照合。共通入力は重複除外。ステージング先のパスは元の固定上流パスに対応付ける。

| 区分 | 入力ファイル数 | 判定 |
|---|---:|---|
| Pico Fido | 42 | AGPL表記41、vault.hは個別表記なし（リポジトリLICENSE） |
| Pico Keys SDK | 65 | AGPL表記63、mbedtls_config.h Apache-2.0、tusb_config.h MIT |
| Mbed TLS | 133 | Apache-2.0 OR GPL-2.0-or-later |
| TinyCBOR | 8 | MIT表記7、tinycbor-version.hは版定義のみ（リポジトリLICENSE） |
| Pico SDK | 209 | BSD-3-Clause表記201、pico_printf MIT2、個別表示なし6（リポジトリLICENSE） |
| TinyUSB | 40 | MIT表記39、rp2040_usb.h個別表示なし（リポジトリLICENSE） |
| KeyCore/SS44 | 33 | 独自部分32、既定配列GPL-2.0-or-later 1 |
| ビルド生成物 | 21 | SDK生成ヘッダー、PIO生成ヘッダー、boot_stage2生成ASM等 |
| ツールチェーンヘッダー | 96 | GCC/newlib/libstdc++の実行環境に属する |

上流497・KeyCore33の固定実ソースに欠落なし。個別表示なしのPico SDK6ファイル: datetime.c、divider.S、xip_cache.c、embedded_end_block.inc.S、embedded_start_block.inc.S、runtime_init_stack_guard.c。各リポジトリのLICENSEを適用の根拠とし、第三者由来の別条件がある場合は優先する。BTstack/CYW43/lwIP/SDK別版Mbed TLSはcompile/deps/link mapに混入なし。TinyUSBのfatfs/SEGGER RTT等もリンク入力なし。

| 構成 | リンクマップで確認したアーカイブからの取込メンバー数 |
|---|---|
| Pico認証3構成 | Mbed TLS 40、TinyCBOR 3、newlib libg.a 70、libgcc 2 |
| SS44 master | Mbed TLS 40、TinyCBOR 3、newlib libg.a 74、libgcc 5、libstdc++ 16 |
| SS44 slave、Pico split左右 | 各newlib libg.a 62、libgcc 1 |

カウントはリンクマップ先頭のアーカイブ取り込み情報であり、最終セクションに残ったシンボルの個数ではない。GCCは13.2.1 20231009（Ubuntu package 15:13.2.rel1-2）、newlib 4.4.0.20231231-2、libstdc++-arm-none-eabi-newlib 15:13.2.rel1-2+26。CMakeの実行版3.31.6、Ninja実行版1.13.2（apt上の版と異なるため実行版を優先）。実行ファイルのSHA256、ライブラリパス・SHA256、パッケージcopyrightはrun 47051420539の生成資料に記録。newlibのパッケージ通知は複数の条件を列挙しLinux等の特定ターゲット限定条件を区別する。ARM bare-metalのlibg.a取込を確認した。GCCランタイム例外は該当表記と対象条件を満たす範囲で適用し、libgcc/libstdc++を一律MIT扱いしない。主要原本文書は [LICENSES](../LICENSES/README.md) に固定版とblob SHAを記録した。

### 配布構成と対応ソース提供方法

独自部分のライセンスはMITとし、上流パッチ・既定配列・ライブラリの条件を保持する。認証込みの統合物ではAGPL-3.0が適用される部分の条件とGPL-3.0部分の条件を両立させる（AGPL-3.0第13条のGPLv3との結合条件、SS44 GPL-2.0-or-laterのGPLv3選択肢を利用）。認証を含まないslave/splitは独立した実際の構成ごとに適用条件を判定し、全UF2へ一律に同じライセンスを付けない。

公式配布時は各UF2と同じ配布場所に次の対応ソースパッケージを用意する。

- 配布コミットに対応したKeyCoreのgit archive（LICENSE、NOTICE、LICENSES、設定、ボード定義、全ビルド・パッチ適用・必要なインストール手順を含む）。
- 固定版の認証・SDK・依存ソース、実際に適用した変更、実際の構成で必要な生成元とビルド設定。再配布条件を満たす使用対象を選び、不要な用途制限依存は混入させない。Gitツリー照合で一致を確認し、Git checkoutを必要とするビルド手順では固定コミットの取得・復元方法も示す。
- 使用したツールチェーンの正確なバージョン、実パッケージの著作権・ライセンス通知、必要なソースパッケージ・変更・取得情報。ビルド用ツールと実際にリンクするランタイムを分けて記録する。
- UF2 SHA256、ソースアーカイブSHA256、コンパイルDB、リンクマップ、再生成コマンドと必要なインストール情報、各ライセンスの条件。配布先と同等の場所で対応ソースを取得可能にし、外部リンクのみへの依存で提供義務を満たしたとみなさない。

Forkでは利用者の変更を含め同じ手順で構成別確認を行う。0002は固定上流の初期構成の調査・生成検証・手順整備として完了。新しい機能・実験構成・実際の正式配布コミットに対する全入力差分と正確なツールチェーンソースパッケージ・対応ソースの最終確認は既存の [0022](../issue/0022-pre-hardware-validation.md) で実施する。現時点では正式リリース、UF2のアップロード、実機検証、法的な権利帰属の保証、バイト同一再現の保証は行わない。
