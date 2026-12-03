# 0072 Managerと実認証器の連携検証

親: [0064 実機検証](0064-hardware-validation.md)
状態: 未着手
進捗: 最終実機検証待ち（前提実装・生成完了後）

関連: [0024](0024-local-management.md)、[0025](0025-manager-access.md)、[0026](0026-passkey-management.md)、[0027](0027-passkey-metadata.md)、[0028](0028-manager-authentication.md)、[0032](0032-credential-inventory.md)、[0034](0034-keymap-history.md)、[0031](0031-encrypted-backup.md)、[0035](0035-selective-backup.md)

## 前提

Manager・OS認証・CTAP接続・個体照合・履歴実装後。試験用デバイスのみ。

## 完了条件

- [ ] 実CTAP一覧・個別削除・誤PIN・権限不足・誤個体・切断・古い選択の拒否を確認。
- [ ] 台帳照合・メモ・ラベル・復元・RAM試験適用と明示復帰を確認。
- [ ] OS認証とデバイス側PIN/UV・物理承認の独立性を確認。
- [ ] 試験対象コミット・UF2 SHA256・基板版・手順・期待値・実測・合否を記録する。

実機未試験。失敗時は原因を記録し、実装チケットの再開または修正起票を行う。実アカウント・秘密を使用しない。

## 0061に伴う追加検証

- [ ] Managerで本体履歴・プロファイルの各上限変更、変更前後のFlash概算・残量・増減表示、容量不足の拒否、縮小時の明示確認、別PCからの本体履歴/プロファイル読出し・復元を確認する。実装は0034/0015。
