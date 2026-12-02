# 作業チケット一覧

チケットのタイトル・状態・親子関係の一覧。各チケットの完了条件と残作業はリンク先を参照する。ホスト試験完了と実機試験完了は区別する。

| ID | タイトル | 状態 | 親 |
|---|---|---|---|
| [0001](0001-initialize.md) | 初期化とローカルビルド準備 | 完了 | — |
| [0002](0002-auth-upstream.md) | 上流認証実装の調査と版固定 | 一部完了 | — |
| [0003](0003-uf2-build.md) | 認証単体 UF2 の生成 | 生成確認完了 | — |
| [0004](0004-auth-host-test.md) | 上流認証エミュレーション試験 | 上流単体・CTAP2/U2F試験成功、製品版試験残り | — |
| [0005](0005-pico-hardware-test.md) | Pico 1 実機認証試験 | 最終実機確認へ延期（A〜Cを先行） | — |
| [0006](0006-keyboard-core.md) | モジュール基盤・キーボードエンジン (B) | ホスト側の基礎実装完了・実機未検証 | — |
| [0007](0007-composite.md) | 認証・キーボード統合 (C) | 試作実装・ホスト検証完了、ARMビルド成功 | — |
| [0008](0008-configuration.md) | 設定通信・設定永続化の基礎 (D) | ホスト側基礎実装完了 | — |
| [0009](0009-vial-import.md) | Vial設定移行ツール (D/E) | オフライン変換完了 | — |
| [0010](0010-configuration-hid.md) | 設定専用HIDと物理設定許可 | 試作実装・ホスト試験完了、ARMビルド成功 | — |
| [0011](0011-configurator.md) | Configurator のオフライン編集 | オフライン試作完了 | — |
| [0012](0012-host-source-bundle.md) | ローカル認証試験用の公開上流ソースアーカイブ | 完了（公開ソース取得と上流単体試験） | — |
| [0013](0013-local-regression.md) | ローカル回帰試験の一括実行 | 完了 | — |
| [0014](0014-prehardware-a-g.md) | A〜G の実機不要作業を先行完了する | 進行中 | — |
| [0015](0015-keymap-journal.md) | 設定の二重スロット永続化 (D) | 保存要求の遅延実行・ホスト試験済み、物理Flash未接続 | [0014](0014-prehardware-a-g.md) |
| [0016](0016-split-protocol.md) | 左右分割通信 (E) | PIO・上位通信・Pico左右UF2生成成功 | [0014](0014-prehardware-a-g.md) |
| [0017](0017-tap-dance.md) | Tap Danceモジュール (G) | Tap/Hold統合処理のホスト試験済み | [0014](0014-prehardware-a-g.md) |
| [0018](0018-ctap-e2e.md) | 認証通信のローカル検証 (A/C) | CTAP2/U2F・PIN変更・管理試験成功 | [0014](0014-prehardware-a-g.md) |
| [0019](0019-ss44-consumer.md) | SS44外部プロジェクト導入 (E) | 左右UF2生成・GPIOホスト試験成功 | [0014](0014-prehardware-a-g.md) |
| [0020](0020-online-configurator.md) | オンライン設定ツール (D) | Pico一括設定・USB世代管理モック試験済み | [0014](0014-prehardware-a-g.md) |
| [0021](0021-oath-expansion.md) | TOTP/HOTP拡張 (G) | HOTP/TOTP計算共通処理・RFCベクトル試験済み | [0014](0014-prehardware-a-g.md) |
| [0022](0022-pre-hardware-validation.md) | 実機前の回帰・評価 (F) | 第1回回帰完了、継続 | [0014](0014-prehardware-a-g.md) |
| [0023](0023-additional-modules.md) | その他の追加モジュール (G) | 範囲整理・実装候補 | [0014](0014-prehardware-a-g.md) |
| [0024](0024-local-management.md) | KeyCoreのローカル統合管理ツール (D/G) | 未着手（後続対応） | [0020](0020-online-configurator.md) |
| [0025](0025-manager-access.md) | 管理ツールの名称・ローカルアクセス制御 (D) | 未着手 | [0024](0024-local-management.md) |
| [0026](0026-passkey-management.md) | パスキー管理 (D/G) | 未着手 | [0024](0024-local-management.md) |
| [0027](0027-passkey-metadata.md) | パスキーのメモ・付加情報 (D/G) | 未着手 | [0024](0024-local-management.md) |
| [0028](0028-manager-authentication.md) | KeyCore Managerの利用者認証方式の検討・実装 (D/G) | 未着手（後続対応） | [0024](0024-local-management.md) |
| [0029](0029-firmware-size.md) | UF2サイズ・Flash/RAM使用量の監視と削減 (F) | Pico 5構成実測済み、SS44実測・前回比較残り | [0022](0022-pre-hardware-validation.md) |
| [0030](0030-entropy.md) | RP2040の乱数生成強化・物理キー入力による追加エントロピー (A/C) | 乱数経路調査・キー間隔混合試作ホスト試験済み | [0018](0018-ctap-e2e.md) |
| [0031](0031-encrypted-backup.md) | KeyCore Managerの暗号化バックアップ・インポートと保存データ保護 (D/G) | OpenPGPファイル入出力・独立復旧鍵試験済み | [0024](0024-local-management.md) |
| [0032](0032-credential-inventory.md) | 認証情報台帳とデバイス故障時の再登録支援 (D/G) | 台帳スキーマ・日時・再登録一覧のホスト試験済み | [0031](0031-encrypted-backup.md) |
| [0033](0033-secret-memory-lifecycle.md) | 秘密情報のRAM保持期間制限と安全な消去 (A/D/G) | RAII消去バッファ試作・ホスト最適化検証済み | [0031](0031-encrypted-backup.md) |
| [0034](0034-keymap-history.md) | キーボード設定の世代管理・試験適用・復元 (D) | 世代管理・RAM試験適用/復帰のホスト試験済み | [0024](0024-local-management.md) |
| [0035](0035-selective-backup.md) | バックアップの対象範囲選択・部分インポート (D/G) | 部分バックアップ内部形式・上書き計画ホスト試験済み | [0031](0031-encrypted-backup.md) |
| [0036](0036-password-manager.md) | KeyCore Managerのパスワードマネージャー機能（将来拡張） | 未着手（初期実装対象外） | [0024](0024-local-management.md) |
| [0037](0037-issue-status.md) | 作業チケット一覧の状態・進捗分離 | 進行中 | [0022](0022-pre-hardware-validation.md) |
