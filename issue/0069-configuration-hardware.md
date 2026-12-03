# 0069 設定HID・SS44物理設定許可の実機検証

親: [0064 実機検証](0064-hardware-validation.md)
状態: 未着手
進捗: 最終実機検証待ち（前提実装・生成完了後）

関連: [0010](0010-configuration-hid.md)、[0019](0019-ss44-consumer.md)、[0020](0020-online-configurator.md)、[0048](0048-ss44-configuration-session.md)、[0049](0049-usb-set-completion.md)

## 前提

Pico統合版、SS44明示RAM設定実験版。GP8配線・LED所有を確認。保存は0067。

## 完了条件

- [ ] CLI/WebHIDでBoard ID・読取・単一変更・対応構成の一括変更と読戻しを確認。
- [ ] 物理許可解除・左右押下/通信断・FIDO busy・短いSET_REPORT・USB reset/suspend/reconnect・重複時の拒否を確認。
- [ ] GP8入力・LED競合・通常版読み取り専用を確認。未実装の一括適用は実装後。
- [ ] 試験対象コミット・UF2 SHA256・基板版・手順・期待値・実測・合否を記録する。

実機未試験。失敗時は原因を記録し、実装チケットの再開または修正起票を行う。実アカウント・秘密を使用しない。
