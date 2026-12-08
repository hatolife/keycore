# 0022 実機前の回帰・評価 (F)

親: [0089 M4 RP2040拡張](0089-expansion.md)
状態: 完了
進捗: 残作業を0102（M3残作業）へ移管し管理上完了。未実施・未合格の受入条件は移管先で継続。

- [x] scripts/test-local.sh all: GCC/Clang C++14警告エラー化・ASan/UBSan各7/7、ステージング1/1、Vial変換2/2、PCクライアント2/2、GUI1/1。計20実行成功。
- [x] SS44外部CMakeプロジェクトのホストCTest 1/1成功 (0019)。
- [x] 上流基本CTAP2 E2Eの6検査成功 (0018)。別試験として記録。
- [ ] 新規Flash/PIO/GUI/Tap Dance統合後の回帰、最新版ARM生成、依存/ライセンス確認。
- [x] 最終実機試験の項目と合否条件を0064配下に集約。

実機段階までPicoへの書き込み・認証登録・TRRS接続は行わない。ActionsはUF2/依存アーカイブ生成専用。未実行の試験を成功に含めない。

## チケット索引の検査

- [x] `python3 scripts/update-issue-index.py` で issue/README.md を再生成可能にする。
- [x] `python3 scripts/update-issue-index.py --check` で不一致を検出する。
- [x] `python3 tests/test_issue_index.py`: ローカル3/3 PASS（状態変更、親欠落・循環・状態欠落、Markdown表エスケープ）。実リポジトリ全チケットの一致検査は別途。

## 第2回の追加検証

- [x] Flash領域境界・PIOドライバー・通信バスの新規ローカル試験、各GCC/Clang ASan/UBSan成功 (0015/0016)。
- [x] SS44 GPIO・既定配列の追加モック、GCC/Clang各成功 (0019)。
- [x] Pico 5種とSS44 2種のUF2生成成功。Actionsでは生成のみ。
- [x] 上流標準/機能縮小各13項目のCTAP2/U2F E2E成功 (0018)。

既存全試験の一括再実行は未実施。Flash実装、設定書き込み、製品版E2E等の残作業は引き続き親チケットで管理する。

## 設定保存・一括適用の追加検証

- [x] journal/keymap_store、keymap_transaction、transaction_featureのGCC/Clang C++14 ASan/UBSanローカル試験各4/4 PASS（合計8実行）。
- [x] Python Flash予約2/2、bulk client3/3、既存Board ID client2/2 PASS。
- [x] ホストGNU ldのFlash上限一致成功・1バイト超過拒否。
- [x] SS44通常master/slave・予約版masterのUF2生成3/3成功 (0015)。

今回の新規/関連試験のみ。全体回帰・製品版への一括適用接続・実機試験は未実施。

## ファームウェアサイズの継続監視

- [x] [0029 UF2サイズ・Flash/RAM使用量の監視と削減](0029-firmware-size.md)。以降の生成・機能追加に合わせて構成別サイズと領域余裕を確認し、肥大化・領域超過を早期に発見する。

## 2026-12-03 ローカル部分回帰

- C++: journal/keymap_store/deferred_save/keymap_transaction/transaction_feature/board_id/dance_pipeline/composite をGCC/Clang C++14 ASan/UBSanで各8/8、計16実行PASS。
- Python: firmware_size 3/3、elf_size 3/3、flash_reservation 2/2、board_id_client 2/2、bulk_client 3/3。
- Chromium online GUI: 6/6 PASS。
- 固定版Mbed TLSによるtiming_entropy GCC/Clang各1/1 PASS。

計37実行成功（同一試験の異なる検査構成を含む）。現在のローカル作業コピーに揃っていた範囲を直接コンパイル・実行し、試験ソースのblob SHAをGitHub側と照合した。完全なCMake/CTest全体、上流CTAP再試験、最新USB世代管理のARM生成、実機は未実施。Pico一括設定を含む前段階の5構成UF2生成成功（run 46963893106）。Actionsは生成のみ。

## Manager履歴・秘密バッファの追加試験

0034: Python履歴5/5、RAM試験適用/取消5/5 PASS。既存config_clientの固定版validate_actionを同内容で使用し、HIDは模擬Client。0033/0030: 固定版Mbed TLSの実ソースを使ったGCC/ClangのASan/UBSan各2/2、-O2各1/1 PASS、objdumpで消去呼出しを確認。全体CMake回帰・ARM生成・実機は未実施。

0021: 固定版Mbed TLSのHOTP/TOTP計算RFCベクトル28件と追加8検査をGCC/Clang C++14 ASan/UBSanで各1実行PASS。製品の有効化なし。新規試験の合計18実行（履歴/試験適用10、消去/乱数6、OATH2）。全体回帰ではない。

## 台帳・部分バックアップ・暗号化試作

0032台帳5/5、0035部分バックアップ5/5、0031 OpenPGP 4/4のローカルPython試験成功。GnuPG 2.4.7の一時鍵リングのみ利用。新規計14件。全体回帰・Windows・実機・ARM生成は未実施。

追加: 暗号化ファイルと独立復旧鍵の試験を追加しOpenPGP 6/6 PASS。ローカル作業コピーのPython全26件（履歴5、試験適用5、台帳5、部分バックアップ5、OpenPGP6）を一括再実行して成功。リポジトリ全体の回帰ではない。config_clientのアクション検証は同内容の関数を利用。実機未試験。

- [x] [0037 作業チケット一覧の状態・進捗分離](0037-issue-status.md)。

0038: 保存HIDと既存保存/一括設定の関連C++試験5件をGCC/Clang ASan/UBSanで各5/5実行成功。実Flash・全体CMakeは未試験。

0038: PC側SaveClient Python 5/5・既存bulk 3/3・board ID 2/2 PASS。模擬通信のみ。実機未試験。

0039: ホストGNU ldを含む予約/UF2検査3/3、GCC/ClangのRP2040予約配置検査各1/1 PASS。合計5実行。実ARM/Flash未試験。

2026-12-03: 保存HID/遅延保存/ジャーナル/設定トランザクションの関連C++試験10実行、PC側保存・一括設定・Board IDのPython試験10件、予約領域境界検査5実行、合計25実行PASS。全体回帰試験ではない。
生成要求: artifact-build `7b65ed88113e8d610c238593ce9dee6b50350f12`（KeyCore `fbc19a4367f0ccc152f53c93a6c63237cdfcfea7`）。Pico 5構成とSS44 3構成のUF2/ELFサイズ出力を要求。Actionsは生成専用。要求push時点の生成結果は未確認。物理Flash保存は未接続のまま。

0040: ReservedFlashとKeymapStoreの模擬試験GCC/Clang C++14 ASan/UBSan各1/1 PASS。実Port・実機・ARM未試験。

0041: C11模擬SDK GCC/Clang各3実行（通常と2種タイムアウト）、C++14アダプター構文検査各1、固定版上流ステージングPython3/3 PASS。計11検査。実ARM・実機未実施。

0042: 起動復元C++14 GCC/Clang各1/1、更新後のC11ポート各3、C++アダプター構文各1、Pico通常/試作版構文各2、固定版ステージング3/3、シェル不正オプション4/4 PASS。実ARM未確認。

## 0040〜0042 関連回帰試験

GCC/Clang C++14 ASan/UBSanで journal/keymap_store/deferred_save/save_feature/rp2040_layout/reserved_flash/startup_restore/keymap_transaction/transaction_feature/board_id/composite 各11/11、計22実行PASS。Python save_client 5、bulk_client 3、board_id_client 2、flash_reservation 3、firmware_size 3、elf_size 3、計19/19 PASS。計41実行。試験・関連ソース23ファイルのblob SHAをGitHub側と照合して一致した。別途0041/0042のC11模擬ポート・構文・ステージング・シェルオプションも確認済み。全リポジトリの回帰ではない。実機・実Flash未試験。

ARM生成要求: [run 46979534393](https://github.com/hatolife/keycore/actions/runs/46979534393)、artifact-build `9e7189fe5224546078b2ef82731d5c669270a781`、KeyCore `0f7e11c634383d6b08d49eefbbce86ded9fec4b7`。予約版Picoの起動時読取り専用復元、UF2/ELFサイズを対象とする。確認時点で生成中、成功・失敗は未確定。Actionsで試験やバイナリ公開は行わない。

0045: mainのUsbSaveCompletion実コードと試験ソースのSHA照合後、GCC/Clang C++14 ASan/UBSan各1/1 PASS。EP0の実USBイベント接続は未実施。

## 実機検証の分離（2026-12-03）

最終実機計画は [0064](0064-hardware-validation.md) 配下に集約。0029の静的監視は完了。初期構成の実行時評価は0073、将来の割当管理は0050。全体回帰・最新構成の生成・依存確認は本チケットで継続する。

## 現実装の全体ホスト回帰（2026-12-03）

対象: main 3e9a09efd703fa82f4330d55a3229b8f03efe063 の今回変更コード（ローカルでblob SHA照合済み）。

- 共通C++ CTest: 通常30/30、GCC ASan/UBSan 30/30、Clang ASan/UBSan 30/30。
- SS44 CTest: 通常11/11、GCC ASan/UBSan 11/11、Clang ASan/UBSan 11/11。
- Python機能試験: 129/129（固定上流ステージング・製品承認・OpenPGP・チケット索引テストを含む）。ブラウザGUI: 8/8。scripts/test-local.sh all に列挙する試験を時間制約のため分割実行した。KCKM共通Codec同期検査成功。issue/README.md はローカルの取得時点の全件検査と、GitHub上の今回変更チケットの行照合を実施した（最新main全件をローカル取得した検査ではない）。
- 製品最小CTAP/U2F 13/13、上流CTest 5/5を再実行して成功。
- Pico実験書込み版 [47014519030](https://github.com/hatolife/keycore/actions/runs/47014519030)、SS44一括RAM版 [47014270937](https://github.com/hatolife/keycore/actions/runs/47014270937)、起動時読取り専用復元版 [47014980012](https://github.com/hatolife/keycore/actions/runs/47014980012) のARM生成成功。Tap Danceの実装はホスト選択式で製品未有効化。これらの生成は最新main全構成の再生成ではない。

現時点の実装の試験は全て成功。SS44実行時Flash書込み・動的Tap Dance設定・Manager統合が未完了のため、最終回帰は未完了とする。依存/ライセンス、0064実機も残る。Actions上で試験は行っていない。

0023: CMake構成選択3/3（内部15構成）、GCC/Clang C++14 ASan/UBSan付き関連部分CTestはTap Dance非搭載各2/2、搭載各4/4、計12実行PASS。対象ソースはGit blob SHAを照合。部分回帰用CMakeプロジェクトでの結果であり、全リポジトリの回帰・最新ARM生成・上流CTAP・実機は未実施。追加試験はscripts/test-local.shおよびSS44 CTestに登録済み。

## 固定上流・ライセンス監査（0002完了）

0002で固定上流8 Gitツリー照合、初期7構成生成、コンパイル入力・リンクマップ・ランタイムの監査、独自部分MITと上流条件の明文化まで実施した。最終構成での追加依存・追加パッチ・リンクマップ、使用したツールチェーンの正確なソースパッケージと通知、対応ソース提供物・再ビルド手順、公開対象のライセンス条件の確認は本チケットの既存「依存/ライセンス確認」で継続する。正式配布は最終確認まで保留。0002の結果は初期構成のもので、将来の全構成に対する許諾の保証ではない。[監査記録](../docs/license-audit.md)。


## 0015固定ソース回帰からの引継ぎ（2026-12-03）

505b5b22a88b24668acf8ea3633f2ce5fca6d62d基準のC++14 ASan/UBSan共通CTestはGCC/Clang各84/85、manager_owner_authのみ失敗（tests/manager_owner_auth.cpp:27、DeletePasskeyのadmit条件）。1005e8b07215714d122cdb0f8163c864379372ee基準では追加されたkeycore_manager_inventory_document_testsのmbedtls/platform_util.h不足で全共通ビルド停止。SS44各24/24、選択保存系各7/7と新規通常保存1/1は成功。失敗を許可条件の緩和で回避せず、0028の認証境界と0027/固定版依存の結合確認を最終全体回帰に残す。詳細は0015。

## 最新ホスト回帰・評価UF2からの引継ぎ（2026-12-04整理）

0025の[検証記録](0025-manager-access.md)（e1b0bfa）を参照。ソース生成149235e（main f97979bと同じ追跡ソース）に70db0b2の試験import修正を適用した `scripts/test-local.sh host` は終了コード0、KeyCore CTest 97/97、SS44 CTest 26/26、Python 49実行単位・290試験、Node/shell・一覧整合性検査PASS。固定版Mbed TLSホスト検証と関連GCC/Clang ASan/UBSan各7/7も0025に記録済み。Pico 1 Basic NCM評価UF2はActions run 47103523242で生成成功（Flash 558336/1048576 B、静的RAM 123652/270336 B）。Secure/TLS込み製品生成や実行時RAMの評価ではない。

今回の整理では新規試験を実行していない。全体sanitized/all、固定上流ステージ・OpenPGP.js相互運用・ブラウザー・FIDOエミュレーション・製品統合後の最新版生成と依存監査は引き続き残す。実機試験は0064配下。状態は作業中。

## 全C++回帰（2026-12-04）

生成専用Actions run 47251765759、artifact 15802666414によりmain `dd86b7f416f23265f3673887880715a468b700db` の追跡ソースを取得、SHA256を確認。ローカル `scripts/test-local.sh host` のGCC -Wall -Wextra -WerrorビルドとCTestは共通102/102、SS44 26/26 PASS。NodeおよびPythonの途中まで成功したが、実行時間制限で停止したため全host成功とは扱わない。最新mainの並行変更、残りPython・ブラウザー・sanitized・固定上流試験・製品生成・実機は未確認。0025の後続実lwIP/TLS結合試験はGCC/Clang各3/3 PASS（個別回帰、全体回帰とは区別）。

### 2026-12-04 追加検証
- dd86b7fの一括ホスト試験で時間切れとなった残りPython 31ファイル、固定上流検査、Codec同期、チケット索引検査を分割実行して成功。並行更新後のmain全件合格を意味しない。
- 64252b9のPico 1 Basic評価ARM生成成功（run 47254782993）。UF2 SHA256一致、Flash 560128/1048576 B、静的RAM 123764/270336 B。実機・Secure製品・ピークRAM未検証。

## 2026-12-04 統合試験の追加

固定ソース795ee8cを起点に共通HTTP読取り排他、設定・履歴共通サービス、HTTP受信枠即時消去、所有者認証ルートを変更し、変更ファイルのblob SHAを照合。SS44履歴・KCHI結合試験、HTTP受信枠/交換試験、所有者認証試験をGCC/Clang C++14 ASan/UBSanで個別PASS。Secure認証/Flashは模擬であり、製品ARM、実機、全体最新回帰の合格とは扱わない。

## 2026-12-04 更新後ローカル回帰

固定ソース795ee8cに今回の変更を反映し、変更ファイルをGitHub blob SHAと照合。共通C++ CTest 103/103、SS44 CTest 26/26 PASS（GCC通常ホストビルド）。固定Mbed TLSの実暗号を利用した所有者ストア/HTTP認証/保存庫解除とアクセス試験をGCC/Clang ASan/UBSan各2/2 PASS。外部暗号ライブラリは通常Releaseビルド。製品ARM・実機・全体sanitized/allは未確認。

追加検証: 固定版Mbed TLSを使う `test-manager-credential-host.sh` 相当の19試験プログラムをGCC/Clang C++14 ASan/UBSanで分割実行し各19/19（計38/38）PASS。実TLS結合試験7eb5224も両コンパイラPASS。ライブラリは通常Releaseビルド、実Flash/製品USB/ARMは未実施。

## 2026-12-06 追加回帰とARM生成

生成専用run 47625178426のKeyCoreソースartifact 15977128240（ZIP SHA256 88fbac43b806408568055ed733bc77247927e167433945360fcc7ad3a3a4bc74）を取得し内包SHA256・元コミットを照合。24d6c4f全体と8f2ca3aの検証済み差分で `scripts/test-local.sh host` 終了0、共通CTest 107/107、SS44 28/28、生成HTML/Node/Pythonの実行対象合格（固定上流、OpenPGP.js、ブラウザー、実機/ARMは同スクリプトではSKIP）。627d2a5のTap Dance差分はblob照合、生成同期・Node 2件・SS44の編集/読取りページCTest 2/2・Clang ASan/UBSan編集ページ1/1 PASS。後者の全host再実行は途中で停止したため全体再合格とは扱わない。

固定上流artifact 15977154501（SHA256 4965a5b7b2876aa8d9f9baff105f95665692ab807c9a161de97196f14b5e600a）・依存artifact 15977573458（SHA256 0c718b072701a17f82527adc728673d5db9cfb42ff4778488f64d67ed3ff96a4）を照合し隔離展開。上流単体5/5、予約領域/製品物理承認、stage-entropy、CTR_DRBG、entropy、OATHの6スクリプト成功。製品最小＋隔離乱数版CTAP 33/33、CTest 5/5 PASS。ARM生成専用run 47625853258（Pico）、47625853295（SS44履歴48）、47625853255（隔離乱数評価）は8f2ca3a相当のソースで全成功。627d2a5の評価ページは製品ファームウェアへ未接続なのでこのUF2に含まない。実機未接続、Secure製品・全sanitized/all・最終統合回帰・実機は未完。

## 2026-12-06 初期統合版の局所検証

共通UF2役割選択の `boot_role.hpp` / `test_boot_role.cpp` はGit blobと一致するローカルGCC/Clang C++14厳格警告・ASan/UBSan各PASS。KCHI取込み追加後の生成JSはソースと一致し、既存Node試験シナリオをV8の模擬fs/vm/Response等で実行してPASS。CSPハッシュ計算・UTF-8本文16358/16384Bを確認。実Node/実ブラウザー、全体回帰、統合ARM生成は別途。実機は次回へ延期。

## 2026-12-06 初期統合版ホスト回帰

固定ソース93de89f（生成アーカイブSHA-256照合）をローカルに展開し、生成チケット一覧を再同期後 `scripts/test-local.sh host` が終了コード0。共通CTest 108/108、SS44 CTest 30/30、C++実Codec付きVial変換、Node.js Manager設定・KCHI取込み、Python各試験、生成HTML同期検査が成功。Vial実ブラウザ試験も別途4/4成功。Manager実ブラウザHTTP試験はローカル環境の管理者URL制限（ERR_BLOCKED_BY_ADMINISTRATOR）により未実施。固定上流追加試験、OpenPGP.js相互運用は依存不足でスキップ。初回ARM生成はnested extern、2回目はUSBレジスタ別名のコンパイルエラー。c28ee20/f5964deで修正、修正後のステージング試験2/2成功。実機未試験。

初期統合版ARM生成 [run 47640856096](https://github.com/hatolife/KeyCore/actions/runs/47640856096) 成功。生成専用ブランチコミット `996e98e0c8bcecdce3ca49c3a28533dc12ac9f11`（mainの実装コミット `f5964de7137a6aad12a6e007d915af55b536580a`）。[artifact 15984265904](https://github.com/hatolife/KeyCore/actions/runs/47640856096/artifacts/15984265904)。取得ZIP SHA256 `ab5d822ff41cd6f5a5f20dc5d2cd31aee7374b4a672bf4203950accecbcbe734`、UF2 SHA256 `c9a7e3cdc4d86e552256d4ac820b00abe4be63a7201b59a7ccc9ad8629a317a7`。両者照合、48KiB予約領域検査2619ブロックPASS。Flash 670464/999424B、静的RAM 236996/270336B（未配置33340B）。実行時RAM余裕・実機USB検出・入力・認証・管理操作は未測定・未試験。

## 2026-12-08 完了範囲・残作業の整理

完了した共通実装から統合検証を集約する（既存実績の転記のみ、新規試験は未実施）。

- [ ] 0006/0008/0015/0017/0018/0034/0081の後続変更を含む最新mainのローカル全体回帰。依存不足で停止/スキップした固定上流・OpenPGP等も必要構成で実施し、GCC/Clang・Node・Python・生成同期を記録する。
- [ ] 0007/0030/0026等の製品統合後、CTAP/U2F正常/拒否/故障注入、物理承認分離、全対象構成のARM/UF2/領域検査。既存33/33等と新結果を区別する。
- [ ] 0008/0034および初期Basic Managerの実ブラウザHTTP通信（ローカルで実行可能な模擬/実HTTP環境を含む）。一覧/差分、編集・RAM適用/復帰、履歴管理、Vial取込み、物理承認・期限/通信失敗/再接続の回帰。実機上の通信は0072。
- [ ] Tap Dance追加モジュール組合せ、NKRO/6KRO切替・記述子/非搭載構成・Vial/保存互換の回帰と対象ARM生成。

実機検証は0064配下を維持し、未検証を合格扱いしない。

## 2026-12-08 完了範囲・残作業の整理

0014の初期対応範囲の先行管理完了に伴い、本チケットの親を0089へ変更する。既存の未実装・未検証項目と進捗を維持し、初期構成に残る受入条件も引き続き追跡する。

## 2026-12-08 M1〜M3のホスト回帰

生成専用ソースrun [47959535716](https://github.com/hatolife/keycore/actions/runs/47959535716)、artifact 16121893739、生成コミット d5d2f44d4b1d483ded0305768d4004112f279ce5（main 9cbfa6b25e493232a30ab2e4ac64ea8d78f71fdf）のアーカイブSHA256 `12e14ba3d3dc214bd26c03997eef915fb4d5be4ce02c2c63eb325abf395f780b` を照合。通常GCC 14.2 C++14厳格警告で共通127/127、SS44標準30/30、SS44拡張5/5、KCH/KCE compact相互運用PASS。時間制限で一括shを分割実行し、一括の終了コード0とはしていない。チケット一覧--check、一覧生成6/6、合成ステージ1/1、WSL/build-auth構文検査成功。

Chromium/Playwright: オフライン3/3、Vial5/5、汎用配置4/4、オンラインWebHID模擬23/23 PASS。Manager実ブラウザ試験は模擬fetchの7ケースを通過した後、ブラウザ生成Originの検査でERR_BLOCKED_BY_ADMINISTRATORにより停止。管理者制限は回避せず、当該試験全体は未完了。Node.js Manager設定等の局所試験は合格。固定上流・OpenPGP.jsは依存不足、未完のPython試験・全体sanitized・新ARM生成・実機は別途追跡する。

並行main更新に伴い、Pico実ボード結合試験対象4ファイルのblob一致を確認し試験を追加した。全体試験は上記固定ソースの結果であり並行更新後のmain全体を保証しない。

## 2026-12-08 初期構成の最終生成・回帰

生成専用コミット `453072e32e17d68882485b2a3be4c65deec5c547`（main `6a173bc7f103386b4103c9eca19d2c7a146ee1b8`）の固定ソースartifact 16124170422をSHA256照合して展開した。共通GCC C++14厳格警告CTest 129/129、SS44標準30/30、実C++ Codec付きVial履歴移行7/7、KCH/KCE相互運用、Node.js KCHI v2設定ページ、HTML生成同期・一覧同期検査PASS。

固定上流artifact 16041711075とホスト依存16040972458を照合。実上流パッチbutton_waitの最小5・複合8シナリオをGCC/Clang各合格（計26）、製品最小CTAP TCPエミュレーター22/22と上流CTest 5/5、予約ポート接続6/6 PASS。複合実USBのCTAP試験や認定試験の代用ではない。

- [Pico生成run 47960861059](https://github.com/hatolife/keycore/actions/runs/47960861059)、artifact 16124255861。ZIP SHA256 `236e202408636a11030cd9a717e9ac7297db7901cf0120287a0bc980d658aeb2`。baseline/minimal/integrated/local-presence/split-master/split-slaveの6 UF2を照合。local-presence UF2 SHA256 `9227eb5264cdb6b9f4ec3ad99b7fab281b09b308a2f3092ffb78623a599a4a10`、Flash 454656/1048576B、静的RAM 90940/270336B。
- [SS44生成run 47960861047](https://github.com/hatolife/keycore/actions/runs/47960861047)、artifact 16123388817。ZIP SHA256 `393a13cdcf726e9d823d849d7541220e027d7064eb21178e648695a98081edae`、共通UF2 SHA256 `9a6c063a46a523c375b12c6b0955bbc6eb3a334e99fd570c6badc7df1fcc1e98`。48KiB予約領域検査2912ブロックPASS、Flash 745472/999424B、静的RAM 225324/270336B。

実行時RAMピーク・実USB・実機は未確認。ブラウザ管理者URL制限によるOrigin試験停止は未解消。上記は固定ソース結果であり並行main変更や全構成sanitized/allの合格ではない。追加機能の回帰も本チケットに残す。

### 追加のローカル回帰

同じ固定ソースに対し、test-local.shに列挙された独立Python試験56本を個別実行して終了コード0。並列実行で時間制限に達したモジュール選択とVial変換は個別再実行で各8/8 PASS。Node.js 16本、OpenPGP.js/GnuPG相互運用（固定artifact 16042115559）、上流チェックアウト検査もPASS。固定上流・OpenPGP.jsの従来の依存不足はこれらの範囲で解消した。一括スクリプトの全モード完走、全構成sanitized、実ブラウザOrigin、並行main変更後の全体回帰は未完了であり作業中を維持する。

### 2026-12-08 追加回帰で発見した復旧HTML試験の不整合

KCIX追加後のHTMLはスクリプト8本を含むが、旧テストが7本を期待して失敗していた。生成物を変えず、期待値とKCIX埋込みの内容照合を修正。固定OpenPGP.js 6.3.3（artifact 16042115559）を使用した実Chromium/Playwrightの復旧HTML/UI/CSP試験がPASS。全スクリプトとスタイルのCSPハッシュ照合も維持する。暗号UIは模擬アダプター、暗号処理自体は別の相互運用試験で検証する。対象ソースはmain 1cf57d0相当の固定アーカイブ。

Manager実ブラウザ試験に明示診断用 `--case mock|origin` を追加。既定allは両試験必須、個別成功を全体成功と扱わない。固定ソース1cf57d0相当のClang ASan/UBSan生成バイナリでmock 7/7 PASS。originは実ブラウザのHTTPナビゲーションがERR_BLOCKED_BY_ADMINISTRATORとなり終了コード1（ループバックHTTPでも同制限を確認）。ポリシーの変更なし。test-local.sh allでは他ブラウザ試験を先に実行し、Originが失敗しても他の結果を取りこぼさない。

## 2026-12-08 全体サニタイザー回帰・環境制限の分離

固定ソースrun [47962944497](https://github.com/hatolife/keycore/actions/runs/47962944497)、artifact 16124591241、生成commit edf2dc3972a74d962ea9b978cc0cd4dd8b43df34（main 1cf57d06e7eee0b8ff3de0db2b9565800a6973e4）。ZIP SHA256 `bcf2ad57261cf313dedb546923529704e6efefa2b2574d008f2363d5e9d48b40`、内側tar SHA256 `d443decb7a45a859c8dbb9680b46e34bff4b36515223365abdc396eed88d4227`を照合。実行環境Debian、GCC 14.2/Clang 17。

- `test-local.sh sanitized` を固定Pico Fido上流とOpenPGP.jsブラウザ向け固定配布JSを指定して実行し終了コード0。GCC/Clang各共通129/129、SS44標準33/33、選択拡張5/5（計334）、Python・Node.js・固定上流ステージ/物理承認・PIN障害試験・OpenPGP.js/GnuPG相互運用・生成同期検査を通過。初回は環境変数でNode向けCJSを指定しハッシュ検査で拒否されたため、固定の `package/dist/openpgp.min.js` を指定して全体再実行した。
- `test-auth-host.sh sanitized` 固定上流単体5/5、終了コード0。CTAPエミュレーター全経路・実USB・ARMはこの試験の対象外。
- 並行追加のSS44 OATH/NKRO結合試験はCMakeLists.txtのblob `2db5bb68ba9e7da3a46f9b82fbb28791175581bd` を照合して反映し、GCC/Clang ASan/UBSan各1/1 PASS。一括拡張回帰の対象にも追加。
- Chromium/Playwright: 台帳・Manager一覧・復旧プレビュー・履歴バックアップ・パスキー・履歴画面の6本、修正済み復旧HTML、Manager模擬fetch7/7成功。管理者によるOriginナビゲーション禁止は継続。模擬試験の成功をOrigin合格としない。
- ARM一括生成要求は0087のLinux生成専用run 47963316869で追跡。実WSLは未確認。新しいM4製品構成や実機受入は別途未完了。

本チケットはOriginの実ブラウザ検証と追加構成の最終回帰が残るため作業中を維持する。

### 2026-12-08 Linux一括実ARM生成成功

[run 47963316869](https://github.com/hatolife/keycore/actions/runs/47963316869) はUbuntu 24.04上で `sh scripts/build-wsl.sh --install-deps --jobs 2 all` を実行し成功。生成commit `14eac31b2cb38e95e8eee324700a653f61563512`（main `f7f68d73ab7d3b7d4339a46d14f993b802bd1570`）。[artifact 16124264619](https://github.com/hatolife/keycore/actions/runs/47963316869/artifacts/16124264619)、ZIP SHA256 `bd69bb1272c34157d140e814cc23068d83446c19ae55a3dd158346044e4899ef`。

取得後、13/13 UF2のSHA256、RP2040 family ID、各ブロックのマジック・連続番号・総数、生成元パス13件、コミットと空のworktree-statusを照合した。予約領域検査はreserved 1865、split-v2 1865、history48 2257、initial-unified 2912ブロックPASS。生成専用workflowでホスト試験は実施していない。既存のbasic5/all13模擬試験と利用者のWSL基本4構成の手動生成実績を維持する。

これで一括スクリプトのLinux実ビルド・集約経路は検証済み。Ubuntu 26.04 WSLでの一括実行は未実施であり、環境固有の受入のみ残る。実機試験や評価版の製品有効化を意味しない。

### 2026-12-08 all回帰の混合バックアップ失敗

固定ソース1cf57d0相当にOATH/NKRO追加試験と今回の試験修正を反映（blob照合）。test-local.sh allはGCC/Clang ASan/UBSan共通129・SS44標準33・拡張6が各168/168合格した後、test_backup_mixed.pyのtest_protected_keyで正しい試験用鍵パスフレーズの復号がBackupCryptoErrorとなり終了コード1。GnuPG 2.4.7/libgcrypt 1.11.0。単独4/4および保護鍵試験5回追加実行は成功したが原因は未確定。混合形式から指定方式以外の鍵パケットを除く局所試作は秘密鍵キャッシュで誤パスフレーズ拒否試験が失敗したため不採用。元の製品コードに戻し両blobを照合済み。M4の0031で鍵キャッシュ・対称鍵試行・agent起動の影響を調査する。合否条件は緩和しない。実ユーザーの鍵は使用していない。

all停止位置以降の未実行項目を独立実行した。履歴暗号、固定上流アーカイブ・索引・WSL模擬・Flash/ELF/UF2/スタック境界、Configurator/Vial/オンライン設定、回復・台帳・パスキー・履歴ブラウザ、上流検査と生成同期検査が終了コード0。Manager HTTP UIは7/7模擬fetch合格後、OriginのブラウザナビゲーションがERR_BLOCKED_BY_ADMINISTRATORで終了コード1。管理者制限を回避していない。元のall失敗を合格へ置き換えない。実機・実WSL確認は0064/0087。並行M4変更後の全体結果ではない。

### 2026-12-08 環境受入記録の自動化

`scripts/check-initial-environment.sh` によりOriginと実WSL basic/allの終了コード・ログ・commit・worktree状態・UF2全ハッシュを独立記録する。7件の模擬試験に合格（非WSLのBLOCKED、Origin失敗後もWSL継続、Origin成功、basic失敗によるall停止、ハッシュ破損、一覧欠落、旧latest再利用拒否）。`test-local.sh` に登録。実WSLおよび実ブラウザOriginの成功は未確認であり、状態は作業中を維持する。

### 2026-12-08 混合バックアップ追加再現調査

現行backup_mixed.py、backup_passphrase.py、backup_packets.pyおよびtest_backup_mixed.pyのblobがmainと一致することを確認。試験専用のRSA保護鍵で、毎回新しい混合暗号文を作り、隔離試験鍵リングのagentを再起動して正しい鍵パスフレーズで復号する12回、同様に誤パスフレーズ拒否直後に正しいパスフレーズで復号する12回が全て成功。失敗時の診断は合成データに限定しstatusの種類のみを採取した。元の障害は再現せず、原因未確定。実装・合否条件は変更しない。

受入スクリプトの実環境動作確認: 以前取得した固定ソース1cf57d0相当のローカルアーカイブにOrigin個別診断版（blob 6d6c84e7c0dc6cf72e8f44862efe327c9598fd06）と受入スクリプト（blob 519534a02da3163ade6a0f61e87309f040b1498a）を反映し、Git記録は独立したローカル試験用リポジトリとして実行した。mainの完全チェックアウトではない。実CMake構成・Manager試験バイナリ生成成功後、ChromiumのOriginナビゲーションはERR_BLOCKED_BY_ADMINISTRATOR。results.tsvはmanager-origin FAIL 1、wsl-basic BLOCKED 1、wsl-all BLOCKED 1、一括終了コード1を記録。ポリシー変更・実機操作なし。受入の成功は未確認。

## 2026-12-08 残作業の移管による完了（利用者指示）

本チケットの残作業・全未達条件・未実施試験の担当を[0102](0102-final-regression.md)（M4）へ移管した。これにより旧票は管理上完了とする。上記の未完了チェック・状態記録は移管時点の履歴として保持し、合格に変更しない。新規試験・製品有効化を行ったものではない。以後の実績・不具合・受入結果は移管先へ記録する。

2026-12-08 所属再整理: 移管先はM4からM3残作業の管理親[0112](0112-m3-remaining.md)配下に変更した。旧票の完了状態、試験履歴、移管した条件は維持する。
