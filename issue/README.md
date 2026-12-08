# 作業チケット一覧

状態は未着手・作業中・完了の3種類。進捗・残作業は別列に記載する。ホスト試験完了と実機試験完了は区別する。詳細は各チケットを参照。

## マイルストーン

A〜Gは初期開発の従来分類。M4はRP2040、M5はRP2350の追加能力、M6は両MCU単体で実現困難な範囲。所属は複数指定可能であり、完了状態とは別。実機試験は0064に集約する。詳細は[ロードマップ](../docs/roadmap.md)。

| ID | マイルストーン | 目標 |
|---|---|---|
| A | 認証基盤 | Pico 1でFIDO2/U2F・PIN・物理承認・永続化を検証する。A01初期化、A02上流固定、A03標準生成、A04機能縮小、A05ホスト試験、A06実機試験。 |
| B | キーボード基盤 | 個別機種に依存しないモジュールとキー入力エンジンを実装・検証する。 |
| C | USB統合 | 認証器・Keyboard HID・設定HIDを共存させ、認証と通常入力の独立性を確認する。 |
| D | 設定・Manager | 設定通信・GUI・設定保存・履歴・管理ツールを実装し、必要な権限と復元手段を検証する。 |
| E | SS44導入 | 左右通信・個別ボード・リポジトリ移管・設定許可・永続化を統合する。 |
| F | 日常使用・回帰試験 | ローカル回帰、容量監視、実機最終評価。未実施の実機試験を完了扱いしない。 |
| G | 追加機能 | Tap Dance・TOTP/HOTP・必要な管理機能を段階的に追加する。未確定の候補をすべて必須にしない。 |
| M4 | RP2040で実現可能な機能拡張 | RP2040で成立する共通機能・限定構成・製品統合。機密機能は既存の有効化条件を満たす場合のみ公開。0089で管理。 |
| M5 | RP2350で実現可能な機能・保護拡張 | RP2350移植、Secure Boot、TrustZone、保護OTP、TRNG、増加RAMを活用する機能。0090で管理。 |
| M6 | 両MCU単体では実現困難な機能 | 長寿命独立巻戻し防止、高度な耐物理攻撃、侵害済みPC等の限界。外部ハードウェア・別アーキテクチャを評価。0091で管理。 |

## チケット一覧

M = マイルストーン。複数所属は / で区切る。A–GはA〜Gすべて。定義と所属は milestones.json で管理する。

| ID | M | タイトル | 状態 | 進捗・残作業 | 親 |
|---|:---:|---|---|---|---|
| [0001](0001-initialize.md) | A | 初期化とローカルビルド準備 | 完了 | 初期化・ローカルビルド準備完了 | — |
| [0002](0002-auth-upstream.md) | A | 上流認証実装の調査と版固定 | 完了 | 固定上流8ツリー照合・7構成生成・依存監査・ライセンス整備完了、最終製品構成は0022 | — |
| [0003](0003-uf2-build.md) | A | 認証単体 UF2 の生成 | 完了 | 生成確認完了 | — |
| [0004](0004-auth-host-test.md) | A | 上流認証エミュレーション試験 | 完了 | 製品最小パッチCTAP・実button_wait模擬試験完了、実機0066 | — |
| [0005](0005-pico-hardware-test.md) | A | Pico 1 実機認証試験 | 作業中 | USB修正後minimalのFIDO HID列挙、PIN追加・変更・再接続後PIN保持、Yubico WebAuthn登録・認証成功。認証資格情報の再接続後保持・負試験・更新保持等は未確認。 | [0064](0064-hardware-validation.md) |
| [0006](0006-keyboard-core.md) | B/M4 | モジュール基盤・キーボードエンジン (B) | 完了 | 共通エンジン・モジュール選択・左右通信・動的RAM設定の実装/ホスト/ARM完了。製品拡張0019/0082、実機0065/0068。 | — |
| [0007](0007-composite.md) | C/M4 | 認証・キーボード統合 (C) | 作業中 | SS44明示ローカル入力3方式・通知接続（未検証）、Pico・Manager・非準拠実験分離・回帰残り | — |
| [0008](0008-configuration.md) | D/M4 | 設定通信・設定永続化の基礎 (D) | 完了 | 設定プロトコル・HID・保存形式・初期GUI/CLI・通常保存基盤の実装/ホスト/ARM完了。拡張0019/0082、実機0067/0069/0072。 | — |
| [0009](0009-vial-import.md) | D/E/M4 | Vial設定移行ツール (D/E) | 作業中 | 対応キー/Tap Dance/入力拡張の限定KCHI v2変換CLI・実ブラウザ合格。一般設定・未対応割当・実ブラウザHTTP/実機残り。 | — |
| [0010](0010-configuration-hid.md) | D | 設定専用HIDと物理設定許可 | 完了 | Pico実験版SET完了証拠・ホスト試験・ARM生成、基本GUI試験完了、実機は0069 | — |
| [0011](0011-configurator.md) | D/M4 | Configurator のオフライン編集 | 作業中 | 汎用配置・実験保存GUI試験済み、製品Manager統合残り | — |
| [0012](0012-host-source-bundle.md) | A | ローカル認証試験用の公開上流ソースアーカイブ | 完了 | 公開ソース取得と上流単体試験完了 | — |
| [0013](0013-local-regression.md) | F | ローカル回帰試験の一括実行 | 完了 | ローカル回帰試験の一括実行を実装・検証済み | — |
| [0014](0014-prehardware-a-g.md) | A–G | A〜G の実機不要作業を先行完了する | 作業中 | 初期5項目の対応範囲を統合・ホスト回帰・SS44共通UF2生成済み。Vial一般設定未対応、Manager実ブラウザHTTP/SS44実機基本確認は未実施。 | — |
| [0015](0015-keymap-journal.md) | D/M4 | 設定の二重スロット永続化 (D) | 完了 | 48KiB通常保存・旧形式移行・起動復元・中断試験・ARM/領域検査完了。履歴v2/製品拡張0082、実機0067/0069/0072。 | [0014](0014-prehardware-a-g.md) |
| [0016](0016-split-protocol.md) | E | 左右分割通信 (E) | 完了 | 実装・ホスト試験・左右ARM生成完了、実機は0068 | [0014](0014-prehardware-a-g.md) |
| [0017](0017-tap-dance.md) | G/M4 | Tap Danceモジュール (G) | 完了 | 初期対応範囲の動的設定・Manager/KCHI・対応Vial変換・ホスト/ARM完了。実機0065、追加仕様0089/0009。 | [0014](0014-prehardware-a-g.md) |
| [0018](0018-ctap-e2e.md) | A/C/M4 | 認証通信のローカル検証 (A/C) | 完了 | 固定上流・製品最小/隔離乱数CTAP/U2Fローカル検証完了（33/33、CTest5/5）。後続統合0007/0030/0022、実機0066/0071。 | [0014](0014-prehardware-a-g.md) |
| [0019](0019-ss44-consumer.md) | E/M4 | SS44サンプルキーボードへの製品機能統合 (E) | 作業中 | 初期統合共通UF2生成・ホスト回帰合格。SS44実機は0068等、Secure/保護設定永続化等は初期実装後。 | [0014](0014-prehardware-a-g.md) |
| [0020](0020-online-configurator.md) | D | オンライン設定ツール (D) | 完了 | 実験CLI/WebHID・安全停止・対象Pico ARM生成確認完了、製品統合/実機は関連チケット | [0014](0014-prehardware-a-g.md) |
| [0021](0021-oath-expansion.md) | G/M4 | TOTP/HOTP拡張 (G) | 作業中 | Manager登録・時刻・表示・HTTPS/UIとHID共通処理の局所試験済み。製品HID・保護保存・個別ポリシー・実機残り。 | [0014](0014-prehardware-a-g.md) |
| [0022](0022-pre-hardware-validation.md) | F/M4 | 実機前の回帰・評価 (F) | 作業中 | 初期統合ホスト108+30件、修正後SS44 Clang ASan/UBSan 30件、Vial実ブラウザ4件、共通UF2生成・照合成功。未実施試験は継続追跡。 | [0014](0014-prehardware-a-g.md) |
| [0023](0023-additional-modules.md) | G | その他の追加モジュール (G) | 完了 | 共通モジュール選択・段階/取消境界・承認分離の関連ホスト試験完了、後続0077〜0081 | [0014](0014-prehardware-a-g.md) |
| [0024](0024-local-management.md) | D/G/M4 | KeyCoreのローカル統合管理ツール (D/G) | 作業中 | Secure登録/復旧UI・実TLS・個体鍵暗号化保存/登録局署名のホスト合格。独立アンカー/製品配線残り。 | [0020](0020-online-configurator.md) |
| [0025](0025-manager-access.md) | D/M4 | 管理ツールの名称・ローカルアクセス制御 (D) | 作業中 | Basic製品接続済み。Secure個体生成/暗号化保存・独立署名検証のホスト合格。実信頼登録/製品統合残り。 | [0024](0024-local-management.md) |
| [0026](0026-passkey-management.md) | D/G/M4 | パスキー管理 (D/G) | 作業中 | 独立CM世代失効の固定Mbed TLSバックエンド試験もGCC/Clang合格。製品Provider/削除・Secure統合残り。 | [0024](0024-local-management.md) |
| [0027](0027-passkey-metadata.md) | D/G/M4 | パスキーのメモ・付加情報 (D/G) | 作業中 | C++台帳検証・Secure HTTP読取/編集・GUI・CM照合単体試験済み、製品の認証済みCM結合/Flash/TLS残り | [0024](0024-local-management.md) |
| [0028](0028-manager-authentication.md) | D/G/M4 | KeyCore Managerの利用者認証方式の検討・実装 (D/G) | 作業中 | 初回登録/復旧HTTP/UI・予約付き再認証のホスト合格。個体鍵保存参照実装を追加。製品アンカー/操作発行残り。 | [0024](0024-local-management.md) |
| [0029](0029-firmware-size.md) | F | UF2サイズ・Flash/RAM使用量の監視と削減 (F) | 完了 | 静的監視・8構成実測完了、実行時評価は0073/0050 | [0022](0022-pre-hardware-validation.md) |
| [0030](0030-entropy.md) | A/C/M4 | RP2040の乱数生成強化・物理キー入力による追加エントロピー (A/C) | 作業中 | ROSCクロック/収集故障注入・実CTR_DRBG負試験合格、拡張スタックARM3構成生成済み。実機評価残り。 | [0018](0018-ctap-e2e.md) |
| [0031](0031-encrypted-backup.md) | D/G/M4 | KeyCore Managerの暗号化バックアップ・インポートと保存データ保護 (D/G) | 作業中 | KCH/KCE v2と入力拡張の暗号化バックアップ往復合格。製品アンカー/入出力・復元GUI残り。 | [0024](0024-local-management.md) |
| [0032](0032-credential-inventory.md) | D/G/M4 | 認証情報台帳とデバイス故障時の再登録支援 (D/G) | 作業中 | 明示再照合・認証付き復元/出力・独立復旧試験済み、C++台帳検証/編集を共有化、製品取得・保存・復旧UI統合残り | [0031](0031-encrypted-backup.md) |
| [0033](0033-secret-memory-lifecycle.md) | A/D/G/M4 | 秘密情報のRAM保持期間制限と安全な消去 (A/D/G) | 作業中 | HTTP/TLS鍵失効・乱数失敗時全出力消去・Release消去呼出し検査済み。製品統合・実機残り。 | [0031](0031-encrypted-backup.md) |
| [0034](0034-keymap-history.md) | D/M4 | キーボード設定の世代管理・試験適用・復元 (D) | 完了 | 基本履歴管理・差分表示・RAM試験適用/復帰・ホスト/ARM完了。v2拡張0082、実ブラウザ0022、実機0067/0072/0073。 | [0024](0024-local-management.md) |
| [0035](0035-selective-backup.md) | D/G/M4 | バックアップの対象範囲選択・部分インポート (D/G) | 作業中 | KCH/KCE v1/v2の選択・抽出・暗号化往復、Secure単一履歴読取り試験合格。製品復元接続残り。 | [0031](0031-encrypted-backup.md) |
| [0036](0036-password-manager.md) | M4/M5 | KeyCore Managerのパスワードマネージャー機能（将来拡張） | 未着手 | 初期実装対象外・将来拡張 | [0024](0024-local-management.md) |
| [0037](0037-issue-status.md) | F | 作業チケット一覧の状態・進捗分離 | 完了 | 状態と進捗の分離・自動生成・ローカル試験完了 | [0022](0022-pre-hardware-validation.md) |
| [0038](0038-save-feature.md) | D | 設定保存要求・結果確認のHID拡張 (D) | 完了 | 保存HID・PCクライアント・模擬試験完了 | [0015](0015-keymap-journal.md) |
| [0039](0039-reserved-layout.md) | D | RP2040予約領域のリンク時・実行時境界検査 (D) | 完了 | 予約シンボル・実容量検査の共通処理とホスト試験完了 | [0015](0015-keymap-journal.md) |
| [0040](0040-reserved-flash-driver.md) | D | 予約Flashドライバーの排他実行基盤 (D) | 完了 | 予約Flash排他ドライバー共通処理・模擬試験完了 | [0015](0015-keymap-journal.md) |
| [0041](0041-rp2040-flash-port.md) | D | 上流共有mutexを利用するRP2040 Flashポート試作 (D) | 完了 | 共有mutexポート・予約版ステージング・模擬試験完了 | [0015](0015-keymap-journal.md) |
| [0042](0042-startup-restore.md) | D | 予約版Picoの起動時読み取り専用復元 (D) | 完了 | 起動時復元接続・ホスト試験・予約版ARM生成完了 | [0015](0015-keymap-journal.md) |
| [0043](0043-reserved-port-build-fix.md) | D | 予約版PicoのCプロトタイプ警告修正 (D) | 完了 | 共有ヘッダー修正・ローカル試験・ARM再生成完了 | [0042](0042-startup-restore.md) |
| [0044](0044-reserved-store.md) | D | 予約Flashと設定保存ストアの接続 (D) | 完了 | 保存ストア接続・DeferredSave統合・ローカル模擬Flash試験完了 | [0015](0015-keymap-journal.md) |
| [0045](0045-usb-control-completion.md) | D | 設定HIDのUSB制御転送完了の検出 (D) | 完了 | USB完了検出・ホスト試験・予約版ARM生成完了 | [0015](0015-keymap-journal.md) |
| [0046](0046-save-task-integration.md) | D | 予約版Picoの保存HIDと外側タスクの接続 (D) | 完了 | 明示実験書込み版の実装・ARM生成確認済み、実機は親チケット | [0015](0015-keymap-journal.md) |
| [0047](0047-save-workflow.md) | D | PC側の明示保存操作と結果照会 (D) | 完了 | 一回限りの保存操作層・既存Client統合試験完了 | [0015](0015-keymap-journal.md) |
| [0048](0048-ss44-configuration-session.md) | D/E | SS44設定HIDの接続世代管理と永続化準備 (D/E) | 完了 | ホスト検証・修正版ARM生成成功、実機は0069 | [0019](0019-ss44-consumer.md) |
| [0049](0049-usb-set-completion.md) | D/E | 設定HID SET_REPORTの実転送完了検査 (D) | 完了 | ホスト検証・修正版ARM生成成功、実機は0069 | [0048](0048-ss44-configuration-session.md) |
| [0050](0050-runtime-memory.md) | M4 | 実行時RAMの予算管理・割当制限（将来拡張） | 作業中 | 16/8KiB独立予約・実行時高水位/ヒープ計測版ARM生成と境界照合済み。実機高水位・割当予算残り。 | — |
| [0051](0051-repository-layout.md) | E | リポジトリ構成整理とSS44の移管 | 完了 | 移管・外部CMake・ホスト試験・ARM生成確認完了、旧ブランチ保持 | — |
| [0052](0052-spec-decisions.md) | A–G | 仕様検討事項（利用者判断） | 完了 | 全12件の利用者判断を記録、実装・検証は関連チケット | — |
| [0053](0053-manager-platform.md) | D | Managerの実装方式 | 完了 | 本体Web UI・複数モード・FIDO独立を決定、実装は0024/0025等 | [0052](0052-spec-decisions.md) |
| [0054](0054-manager-auth-choice.md) | D/G | Managerの利用者認証方式 | 完了 | 専用PIN/パスフレーズ・復旧方針を決定、実装は0028 | [0052](0052-spec-decisions.md) |
| [0055](0055-backup-crypto-choice.md) | D/G | バックアップ暗号化方式・復旧鍵 | 完了 | 暗号方式・鍵管理・復旧UI方針決定、実装は0031/0035 | [0052](0052-spec-decisions.md) |
| [0056](0056-local-storage-choice.md) | D/G | Managerの通常保存時のデータ保護 | 完了 | 本体保存・機能別ロック・共有出力方針を決定、実装は0031/0033/0034/0035 | [0052](0052-spec-decisions.md) |
| [0057](0057-oath-choice.md) | G | TOTP/HOTPのシード管理・コード出力 | 完了 | モジュール・移行・出力・承認・時刻・登録・選択を決定、実装は0021等 | [0052](0052-spec-decisions.md) |
| [0058](0058-ss44-permission-choice.md) | D/E | SS44の設定変更許可方式 | 完了 | 物理許可の選択・無効化・期限・承認分離・排他を決定、実装は0019/0025等 | [0052](0052-spec-decisions.md) |
| [0059](0059-entropy-choice.md) | A/C | 認証器の乱数生成・再シード方式 | 完了 | 乱数源・補助入力・再シード・異常時方針決定、実装は0030等 | [0052](0052-spec-decisions.md) |
| [0060](0060-keyboard-modules-choice.md) | G | 追加キーボード機能の採用範囲 | 完了 | 初期Tap Dance・後続5機能・モジュール境界・Vial移行方針決定 | [0052](0052-spec-decisions.md) |
| [0061](0061-ondevice-history-choice.md) | D | キーボード設定履歴の保存先 | 完了 | 初期本体保存・履歴3/プロファイル3・可変数・容量概算、将来保存先選択を決定 | [0052](0052-spec-decisions.md) |
| [0062](0062-license-choice.md) | A | KeyCoreのライセンス・配布方針 | 完了 | 独自部分MIT・上流条件維持・サンプル配布/Fork生成を決定、監査は0002 | [0052](0052-spec-decisions.md) |
| [0063](0063-presence-choice.md) | A/C | 通常物理キーによる認証承認 | 完了 | 承認方式選択・非準拠実験モード・ボード既定・通知・入力抑止を決定 | [0052](0052-spec-decisions.md) |
| [0064](0064-hardware-validation.md) | A/B/C/D/E/F/G/M4 | 実機検証 | 作業中 | Pico 1実機でFIDO登録・認証/PIN、キーボード基本入力、WebHID設定読取り、NCM Basic読取り・物理診断版状態遷移8項目・非診断版複合動作8項目合格。各子の残条件・SS44等は継続検証。 | — |
| [0065](0065-keyboard-hardware.md) | B/E/F/G/M4 | キーボード入力・操作感の実機検証 | 作業中 | Pico 1 integratedの3キー入力・Mod Tap・Layer Tap・解放の基本7項目合格。SS44全キー、連続入力、切断復帰、Tap Dance等は未確認。 | [0064](0064-hardware-validation.md) |
| [0066](0066-composite-hardware.md) | A/C/F/M4 | 複合USB・認証物理承認の実機検証 | 作業中 | Pico 1 integratedの複合USB・FIDO/Keyboard/設定HID列挙、WebAuthn、基本入力7項目、WebHID読取りに成功。NCM非診断版でManager有効中と停止後のKeyboard/FIDO2動作も成功。認証待ち中の入力・厳密な並行動作と負試験は未確認。 | [0064](0064-hardware-validation.md) |
| [0067](0067-flash-hardware.md) | D/E/F/M4 | 設定Flash永続化・電源断の実機検証 | 未着手 | 最終実機検証待ち（前提実装・生成完了後） | [0064](0064-hardware-validation.md) |
| [0068](0068-split-hardware.md) | E/F/M4 | 左右分割通信・PIO電気特性の実機検証 | 未着手 | SS44共通UF2生成・SHA256照合済み、次回実機検証待ち。 | [0064](0064-hardware-validation.md) |
| [0069](0069-configuration-hardware.md) | D/E/F/M4 | 設定HID・SS44物理設定許可の実機検証 | 作業中 | Pico 1通常integratedのWindows/Chromium WebHIDによるBoard ID・キーマップ読取り成功。書込み拒否・実験版変更・SS44は未確認。 | [0064](0064-hardware-validation.md) |
| [0070](0070-oath-hardware.md) | F/G/M4 | TOTP/HOTPの実機検証 | 未着手 | 最終実機検証待ち（前提実装・生成完了後） | [0064](0064-hardware-validation.md) |
| [0071](0071-entropy-hardware.md) | A/C/F/M4 | 乱数源・補助エントロピーの実機評価 | 未着手 | 拡張スタック隔離ROSC ARM3構成生成・境界照合済み。実機測定待ち。 | [0064](0064-hardware-validation.md) |
| [0072](0072-manager-hardware.md) | D/F/G/M4 | Managerと実認証器の連携検証 | 作業中 | Pico物理診断版の状態遷移8項目・非診断版複合動作8項目合格、非診断版UF2 SHA256・Flash/RAM静的計測値採取済み。ビルドコミット、厳密な並行動作、書込み/永続化・Secure・SS44等は未確認。 | [0064](0064-hardware-validation.md) |
| [0073](0073-runtime-memory-hardware.md) | F/M4 | 初期構成の実行時RAM・安定性評価 | 作業中 | 16/8KiB実行時計測SS44 UF2/ELF生成済み。実機の両コア・ヒープ高水位、長時間負荷残り。 | [0064](0064-hardware-validation.md) |
| [0074](0074-secret-memory-hardware.md) | A/D/F/G/M4 | 秘密情報寿命・消去の実機評価 | 未着手 | 最終実機検証待ち（前提実装・生成完了後） | [0064](0064-hardware-validation.md) |
| [0075](0075-keyboard-repository-policy.md) | B/E | サンプルキーボードと利用者のFork運用方針 | 完了 | 管理方針を確定しREADME・開発規約・移管計画に記録 | [0051](0051-repository-layout.md) |
| [0076](0076-lost-device-revocation.md) | M4 | 盗難・紛失時の認証情報無効化支援（将来拡張） | 未着手 | 初期実装対象外・将来拡張 | [0032](0032-credential-inventory.md) |
| [0077](0077-combo-module.md) | M4 | Comboモジュール（初期実装後） | 作業中 | SS44評価ARM・Manager/KCH v2・Vial物理キー一意変換のホスト合格。未対応Combo条件・実機残り。 | [0023](0023-additional-modules.md) |
| [0078](0078-macro-module.md) | M4 | Macroモジュール（初期実装後） | 作業中 | SS44評価ARM・Manager/KCH v2・Vialキー操作Macro変換のホスト合格。複数スロット/定型文/繰返し・実機残り。 | [0023](0023-additional-modules.md) |
| [0079](0079-one-shot-module.md) | M4 | One Shotモジュール（初期実装後） | 作業中 | SS44評価ARM・Manager/KCH v2・Vial OSM/OSL限定変換のホスト合格。ロック等の挙動差・実機残り。 | [0023](0023-additional-modules.md) |
| [0080](0080-key-override-module.md) | M4 | Key Overrideモジュール（初期実装後） | 作業中 | SS44評価ARM・Manager/KCH v2・Vial Key Override限定変換のホスト合格。未対応オプション・実機残り。 | [0023](0023-additional-modules.md) |
| [0081](0081-nkro-module.md) | M4 | NKROモジュール（初期実装後） | 完了 | 選択式NKRO/Boot実装・ホスト試験・固定依存ARM/UF2照合完了。実機0065/0066/0073、最終回帰0022。 | [0023](0023-additional-modules.md) |
| [0082](0082-history-capacity.md) | D/M4 | 本体設定履歴・プロファイルの容量算定と保存設計 (D) | 作業中 | 48KiB KCH v2評価構成・移行/容量表示・模擬Flash合格。製品標準化・最終ARM/回帰・Vial/バックアップ・実機残り。 | [0089](0089-expansion.md) |
| [0083](0083-rp2350-board.md) | M5 | RP2350移行・新規基板（M5） | 未着手 | M5の移植・基板・TRNG担当。既存方針を継承し未着手。 | [0090](0090-rp2350-expansion.md) |
| [0084](0084-history-flash-budget-choice.md) | D | 初期設定履歴のFlash予約容量 (D) | 完了 | B案48KiB採用決定、実装・検証は0082/0015等 | [0052](0052-spec-decisions.md) |
| [0085](0085-mono-led-notification.md) | M4 | 単色LEDの汎用設定通知ドライバー（将来拡張） | 未着手 | 初期SS44には不要、汎用通知バックエンドとして分離 | — |
| [0086](0086-pico-hardware-readiness.md) | A/F | Pico 1 初回実機検証の準備 | 完了 | 最小認証版UF2を取得・照合し、ローカル試験と書込み手順を記録。実機検証は0005。 | [0014](0014-prehardware-a-g.md) |
| [0087](0087-wsl-build.md) | A/E/F/M4 | WSLビルド環境構築と一括UF2生成 | 作業中 | 手順書・一括sh登録、基本4構成の手動生成成功。一括shの実WSL実行・追加構成検証待ち | — |
| [0088](0088-ss44-unified-firmware.md) | E | SS44左右共通ファームウェア | 完了 | 共通UF2実装・ホスト試験・固定依存ARM生成・SHA256/予約領域検査完了。実機検証は0068へ移管（未実施）。 | [0019](0019-ss44-consumer.md) |
| [0089](0089-expansion.md) | M4 | M4 RP2040で実現可能な機能拡張 | 作業中 | RP2040共通機能・限定製品構成を継続。Secure製品条件未成立。OATH Manager/HID共通実装進行中。M5/M6へ能力別分離。 | — |
| [0090](0090-rp2350-expansion.md) | M5 | M5 RP2350で実現可能な機能・保護拡張 | 未着手 | 能力別再編で起票。既存0083を移管。基板仕様・不可逆設定は未決定。 | — |
| [0091](0091-advanced-expansion.md) | M6 | M6 両MCU単体では実現困難な機能 | 未着手 | 能力別再編で起票。外部ハードウェア・別アーキテクチャの評価を分離。 | — |
| [0092](0092-independent-anchor.md) | M6 | 独立した長寿命データ巻戻し防止 | 未着手 | 既存アンカー契約と模擬試験を継承。実製品の独立アンカー未成立。 | [0091](0091-advanced-expansion.md) |
| [0093](0093-rp2350-security.md) | M5 | RP2350ハードウェアセキュリティ活用 | 未着手 | RP2350固有保護を分離。不可逆設定未実施。 | [0090](0090-rp2350-expansion.md) |
| [0094](0094-peripheral-modules.md) | M4 | RP2040対応追加周辺機器モジュール | 未着手 | 外部RTC・センサー等の共通連携を分離。部品選定未決定。 | [0089](0089-expansion.md) |
| [0095](0095-external-clients.md) | M4 | 外部認証器・限定クライアント連携 | 未着手 | RP2040で成立する限定連携を評価。製品公開は条件付き。 | [0089](0089-expansion.md) |
| [0096](0096-rp2350-vault.md) | M5 | RP2350大容量本体保管庫・高負荷連携 | 未着手 | 0036のRP2350以降想定を継承。M4の限定共通処理と分離。 | [0090](0090-rp2350-expansion.md) |
| [0097](0097-security-limits.md) | M6 | 高度な耐物理攻撃・信頼できない外部環境への対策 | 未着手 | 両MCUで保証困難な要求を分離。代替策未決定。 | [0091](0091-advanced-expansion.md) |
| [0098](0098-rp2040-anchor-feasibility.md) | M4 | RP2040用保護保存・外部アンカー成立性評価 | 未着手 | 保護Storeの製品条件を評価。追加部品採用は未決定。 | [0089](0089-expansion.md) |
