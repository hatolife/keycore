# 0069 設定HID・SS44物理設定許可の実機検証

親: [0064 実機検証](0064-hardware-validation.md)
状態: 作業中
進捗: Pico 1通常integratedのWindows/Chromium WebHIDによるBoard ID・キーマップ読取り成功。書込み拒否・実験版変更・SS44は未確認。

関連: [0010](0010-configuration-hid.md)、[0019](0019-ss44-consumer.md)、[0020](0020-online-configurator.md)、[0048](0048-ss44-configuration-session.md)、[0049](0049-usb-set-completion.md)

## 前提

Pico通常統合版（読取専用）、SET完了証拠付きPico明示実験版、SS44明示RAM/承認保存実験版。GP8配線・LED所有を確認。保存は0067。

## 完了条件

- [ ] CLI/WebHIDでBoard ID・読取・単一変更・対応構成の一括変更と読戻しを確認。
- [ ] 物理許可解除・左右押下/通信断・FIDO busy・短いSET_REPORT・USB reset/suspend/reconnect・重複時の拒否を確認。
- [ ] GP8入力・LED競合・Pico/SS44通常版読み取り専用を確認。通常版は物理許可入力後も単一Set/一括開始を拒否する。
- [ ] Windows HIDAPIとChromium WebHIDの16バイトFeature Report相互運用、送受信・接続/切断時間切れ後の追加通信停止、新規保存専用op9の受付番号衝突拒否、旧版への書込みフォールバックなしを確認。保存の実Flash・再起動は0067。
- [ ] 既存WS2812のRGB/白色/なし、FIDO/USB優先表示、承認待ち・許可・保存・結果不明の区別、通知無効時にも権限が変わらないことを確認。物理単色LED汎用ドライバーは将来拡張。
- [ ] 試験対象コミット・UF2 SHA256・基板版・手順・期待値・実測・合否を記録する。

Pico 1通常integratedの読取り実機試験を実施済み。失敗時は原因を記録し、実装チケットの再開または修正起票を行う。実アカウント・秘密を使用しない。

## 2026-12-06 Pico 1通常integrated WebHID読取り試験

- 利用者からKeyCore Online Configuratorの「読み込み完了。」画面を受領。Pico Keyを選択し、Board ID `0x5049434f` とLayer 0の3キー `4/2/0/1`、`5/0/1/1`、`6/0/0/0` が既定マップと一致。設定専用HIDの実通信と読取りを合格とする。
- 物理承認状態照会は未対応と表示され、通常版の仕様と整合。Layer 1の個別表示、書込み要求の拒否、再接続、CLI/HIDAPI、保存は今回未確認。認証待ち中の並行動作も別途確認する。実際のビルドコミット・UF2 SHA-256は未採取。
