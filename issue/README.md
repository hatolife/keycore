# 作業チケット一覧

状態は未着手・作業中・完了の3種類。進捗・残作業は別列に記載する。ホスト試験完了と実機試験完了は区別する。詳細は各チケットを参照。

| ID | タイトル | 状態 | 進捗・残作業 | 親 |
|---|---|---|---|---|
| [0001](0001-initialize.md) | 初期化とローカルビルド準備 | 完了 | 初期化・ローカルビルド準備完了 | — |
| [0002](0002-auth-upstream.md) | 上流認証実装の調査と版固定 | 作業中 | 一部完了。全依存のライセンス・再現性検証残り | — |
| [0003](0003-uf2-build.md) | 認証単体 UF2 の生成 | 完了 | 生成確認完了 | — |
| [0004](0004-auth-host-test.md) | 上流認証エミュレーション試験 | 作業中 | 上流単体・CTAP2/U2F試験成功、製品版試験残り | — |
| [0005](0005-pico-hardware-test.md) | Pico 1 実機認証試験 | 未着手 | 最終実機確認へ延期（A〜Cを先行） | — |
| [0006](0006-keyboard-core.md) | モジュール基盤・キーボードエンジン (B) | 作業中 | ホスト側の基礎実装完了・実機未検証 | — |
| [0007](0007-composite.md) | 認証・キーボード統合 (C) | 作業中 | 試作実装・ホスト検証完了、ARMビルド成功。実機試験残り | — |
| [0008](0008-configuration.md) | 設定通信・設定永続化の基礎 (D) | 作業中 | ホスト側基礎実装完了、Flash永続化残り | — |
| [0009](0009-vial-import.md) | Vial設定移行ツール (D/E) | 作業中 | オフライン変換完了、追加設定の移行・GUI統合残り | — |
| [0010](0010-configuration-hid.md) | 設定専用HIDと物理設定許可 | 作業中 | 試作実装・ホスト試験完了、ARMビルド成功。永続化・実機確認残り | — |
| [0011](0011-configurator.md) | Configurator のオフライン編集 | 作業中 | オフライン試作完了、USB接続・物理配置等残り | — |
| [0012](0012-host-source-bundle.md) | ローカル認証試験用の公開上流ソースアーカイブ | 完了 | 公開ソース取得と上流単体試験完了 | — |
| [0013](0013-local-regression.md) | ローカル回帰試験の一括実行 | 完了 | ローカル回帰試験の一括実行を実装・検証済み | — |
| [0014](0014-prehardware-a-g.md) | A〜G の実機不要作業を先行完了する | 作業中 | A〜Gの実機不要作業を継続中 | — |
| [0015](0015-keymap-journal.md) | 設定の二重スロット永続化 (D) | 作業中 | Pico実験書込み版ARM生成済み、PC保存操作・SS44・実機検証残り | [0014](0014-prehardware-a-g.md) |
| [0016](0016-split-protocol.md) | 左右分割通信 (E) | 作業中 | PIO・上位通信・Pico左右UF2生成成功、実機確認残り | [0014](0014-prehardware-a-g.md) |
| [0017](0017-tap-dance.md) | Tap Danceモジュール (G) | 作業中 | Tap/Hold統合処理のホスト試験済み、ボード・動的設定接続残り | [0014](0014-prehardware-a-g.md) |
| [0018](0018-ctap-e2e.md) | 認証通信のローカル検証 (A/C) | 作業中 | CTAP2/U2F・PIN変更・管理試験成功、製品版試験残り | [0014](0014-prehardware-a-g.md) |
| [0019](0019-ss44-consumer.md) | SS44外部プロジェクト導入 (E) | 作業中 | 専用GPIOとRAM設定のホスト統合試験済み、ARM再生成・永続化残り | [0014](0014-prehardware-a-g.md) |
| [0020](0020-online-configurator.md) | オンライン設定ツール (D) | 作業中 | Pico一括設定・USB世代管理のARM生成成功、実USB未確認 | [0014](0014-prehardware-a-g.md) |
| [0021](0021-oath-expansion.md) | TOTP/HOTP拡張 (G) | 作業中 | HOTP/TOTP計算共通処理・RFCベクトル試験済み、認証・保存接続残り | [0014](0014-prehardware-a-g.md) |
| [0022](0022-pre-hardware-validation.md) | 実機前の回帰・評価 (F) | 作業中 | 部分回帰試験済み、全体回帰・実機前評価を継続 | [0014](0014-prehardware-a-g.md) |
| [0023](0023-additional-modules.md) | その他の追加モジュール (G) | 作業中 | 範囲整理・実装候補 | [0014](0014-prehardware-a-g.md) |
| [0024](0024-local-management.md) | KeyCoreのローカル統合管理ツール (D/G) | 作業中 | 台帳・履歴・暗号化バックアップと認証付きRAM台帳API試作済み、統合GUI残り | [0020](0020-online-configurator.md) |
| [0025](0025-manager-access.md) | 管理ツールの名称・ローカルアクセス制御 (D) | 作業中 | 操作別権限・RAM台帳API試験済み、OS認証・通信境界残り | [0024](0024-local-management.md) |
| [0026](0026-passkey-management.md) | パスキー管理 (D/G) | 未着手 | パスキー一覧・削除等の実装待ち | [0024](0024-local-management.md) |
| [0027](0027-passkey-metadata.md) | パスキーのメモ・付加情報 (D/G) | 作業中 | コメント・ラベル・暗号化バックアップ・認証付きRAM台帳API試験済み、個体照合・GUI残り | [0024](0024-local-management.md) |
| [0028](0028-manager-authentication.md) | KeyCore Managerの利用者認証方式の検討・実装 (D/G) | 作業中 | 短命セッション・重要操作の単回再認証試験済み、OS認証接続残り | [0024](0024-local-management.md) |
| [0029](0029-firmware-size.md) | UF2サイズ・Flash/RAM使用量の監視と削減 (F) | 作業中 | Pico/SS44全8構成実測・前回比較済み、動的RAM評価残り | [0022](0022-pre-hardware-validation.md) |
| [0030](0030-entropy.md) | RP2040の乱数生成強化・物理キー入力による追加エントロピー (A/C) | 作業中 | 乱数経路調査・キー間隔混合試作ホスト試験済み | [0018](0018-ctap-e2e.md) |
| [0031](0031-encrypted-backup.md) | KeyCore Managerの暗号化バックアップ・インポートと保存データ保護 (D/G) | 作業中 | OpenPGPファイル入出力・独立復旧鍵試験済み | [0024](0024-local-management.md) |
| [0032](0032-credential-inventory.md) | 認証情報台帳とデバイス故障時の再登録支援 (D/G) | 作業中 | 台帳スキーマ・日時・再登録一覧のホスト試験済み | [0031](0031-encrypted-backup.md) |
| [0033](0033-secret-memory-lifecycle.md) | 秘密情報のRAM保持期間制限と安全な消去 (A/D/G) | 作業中 | RAII消去バッファ試作・ホスト最適化検証済み | [0031](0031-encrypted-backup.md) |
| [0034](0034-keymap-history.md) | キーボード設定の世代管理・試験適用・復元 (D) | 作業中 | 世代管理・RAM試験適用/復帰のホスト試験済み | [0024](0024-local-management.md) |
| [0035](0035-selective-backup.md) | バックアップの対象範囲選択・部分インポート (D/G) | 作業中 | 部分バックアップ内部形式・上書き計画ホスト試験済み | [0031](0031-encrypted-backup.md) |
| [0036](0036-password-manager.md) | KeyCore Managerのパスワードマネージャー機能（将来拡張） | 未着手 | 初期実装対象外・将来拡張 | [0024](0024-local-management.md) |
| [0037](0037-issue-status.md) | 作業チケット一覧の状態・進捗分離 | 完了 | 状態と進捗の分離・自動生成・ローカル試験完了 | [0022](0022-pre-hardware-validation.md) |
| [0038](0038-save-feature.md) | 設定保存要求・結果確認のHID拡張 (D) | 完了 | 保存HID・PCクライアント・模擬試験完了 | [0015](0015-keymap-journal.md) |
| [0039](0039-reserved-layout.md) | RP2040予約領域のリンク時・実行時境界検査 (D) | 完了 | 予約シンボル・実容量検査の共通処理とホスト試験完了 | [0015](0015-keymap-journal.md) |
| [0040](0040-reserved-flash-driver.md) | 予約Flashドライバーの排他実行基盤 (D) | 完了 | 予約Flash排他ドライバー共通処理・模擬試験完了 | [0015](0015-keymap-journal.md) |
| [0041](0041-rp2040-flash-port.md) | 上流共有mutexを利用するRP2040 Flashポート試作 (D) | 完了 | 共有mutexポート・予約版ステージング・模擬試験完了 | [0015](0015-keymap-journal.md) |
| [0042](0042-startup-restore.md) | 予約版Picoの起動時読み取り専用復元 (D) | 完了 | 起動時復元接続・ホスト試験・予約版ARM生成完了 | [0015](0015-keymap-journal.md) |
| [0043](0043-reserved-port-build-fix.md) | 予約版PicoのCプロトタイプ警告修正 (D) | 完了 | 共有ヘッダー修正・ローカル試験・ARM再生成完了 | [0042](0042-startup-restore.md) |
| [0044](0044-reserved-store.md) | 予約Flashと設定保存ストアの接続 (D) | 完了 | 保存ストア接続・DeferredSave統合・ローカル模擬Flash試験完了 | [0015](0015-keymap-journal.md) |
| [0045](0045-usb-control-completion.md) | 設定HIDのUSB制御転送完了の検出 (D) | 完了 | USB完了検出・ホスト試験・予約版ARM生成完了 | [0015](0015-keymap-journal.md) |
| [0046](0046-save-task-integration.md) | 予約版Picoの保存HIDと外側タスクの接続 (D) | 完了 | 明示実験書込み版の実装・ARM生成確認済み、実機は親チケット | [0015](0015-keymap-journal.md) |
| [0047](0047-save-workflow.md) | PC側の明示保存操作と結果照会 (D) | 完了 | 一回限りの保存操作層・既存Client統合試験完了 | [0015](0015-keymap-journal.md) |
| [0048](0048-ss44-configuration-session.md) | SS44設定HIDの接続世代管理と永続化準備 (D/E) | 作業中 | 専用GPIO・明示RAM版ホスト検証済み、ARM警告修正・再生成残り | [0019](0019-ss44-consumer.md) |
| [0049](0049-usb-set-completion.md) | 設定HID SET_REPORTの実転送完了検査 (D) | 作業中 | SET完了証拠・SS44 RAMホスト検証済み、ARM警告修正・再生成残り | [0048](0048-ss44-configuration-session.md) |
| [0050](0050-runtime-memory.md) | 実行時RAMの予算管理・割当制限（将来拡張） | 未着手 | 初期実装対象外・将来拡張 | — |
| [0051](0051-repository-layout.md) | リポジトリ構成整理とSS44の移管 | 未着手 | 移管方針決定・実際の移動は後続 | — |
