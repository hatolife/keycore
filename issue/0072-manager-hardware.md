# 0072 Managerと実認証器の連携検証

親: [0064 実機検証](0064-hardware-validation.md)
状態: 作業中
進捗: SS44 Basic NCM評価UF2生成・予約領域検査済み、実USB/ブラウザー・物理承認・実Flash試験待ち、Secureは前提実装待ち

関連: [0024](0024-local-management.md)、[0025](0025-manager-access.md)、[0026](0026-passkey-management.md)、[0027](0027-passkey-metadata.md)、[0028](0028-manager-authentication.md)、[0032](0032-credential-inventory.md)、[0034](0034-keymap-history.md)、[0031](0031-encrypted-backup.md)、[0035](0035-selective-backup.md)

## 前提

Manager・OS認証・CTAP接続・個体照合・履歴実装後。試験用デバイスのみ。

## 完了条件

- [ ] 実CTAP一覧・個別削除・誤PIN・権限不足・誤個体・切断・古い選択の拒否を確認。
- [ ] 台帳照合・メモ・ラベル・復元・RAM試験適用と明示復帰を確認。
- [ ] OS認証とデバイス側PIN/UV・物理承認の独立性を確認。
- [ ] 試験対象コミット・UF2 SHA256・基板版・手順・期待値・実測・合否を記録する。

Pico 1 NCM評価版の初回実機試験を実施済み。失敗時は原因を記録し、実装チケットの再開または修正起票を行う。実アカウント・秘密を使用しない。

## 0061に伴う追加検証

- [ ] Managerで本体履歴・プロファイルの各上限変更、変更前後のFlash概算・残量・増減表示、容量不足の拒否、縮小時の明示確認、別PCからの本体履歴/プロファイル読出し・復元を確認する。実装は0034/0015。

## 2026-12-06 Pico 1 Manager NCM評価版（Windows）

- 利用者報告: USB Composite Device、FIDO HID（MI_00）、Keyboard HID（MI_01）はOK。Network Interface（MI_02）はError、Get-NetAdapterではNot Present、IP未割当。
- ProblemCode 10、ProblemStatus 0x80000005（STATUS_BUFFER_OVERFLOW）、Service UsbNcm、INF usbncm.inf、Class 02/SubClass 0d/Protocol 00。DHCP/HTTP/GP5起動の実通信は未到達。
- 固定TinyUSB 86ad6e56 のNCM NTBパラメーターのwNdbInDivisor/wNdbOutDivisorは1。上流 [#3913](https://github.com/hathach/tinyusb/issues/3913) のWindows互換障害に対する [#3914](https://github.com/hathach/tinyusb/pull/3914)（merge 7b787daa）を既存ステージング処理にバックポートし両方4へ変更。上流の報告とはNTSTATUSが異なるので同一原因と断定しない。固定依存自体は変更しない。
- 単独/保存併用のステージ試験fixtureを更新。回帰実行、修正版ARM/UF2生成、USB再試験、実際の試験ビルドコミットとSHA-256の採取は未実施。

### NTB修正後の再試験とMAC文字列修正（2026-12-06）

- `522d69e` 修正後の利用者報告でもNetwork InterfaceはError/Not Present、MAC表示なし、IP未割当。FIDO/Keyboard/複合USBの列挙はOK。修正後ProblemStatusと実ビルドSHAは未採取。
- 固定Pico Keys SDK `7c5f4d9b` の `tud_descriptor_string_cb` はindex 5で12桁MACを生成した後、共通処理が文字列 `MAC` を追記して15文字（32byte）を返す。Microsoft公開NCMホスト実装 `host/device.cpp` のMAC読取りバッファはWCHAR[12]。初回のSTATUS_BUFFER_OVERFLOWと整合する有力候補。
- `stage-manager-basic.py` でMAC生成直後に長さを設定してreturnし、26byteの文字列記述子を返す。Pico/SS44 NCMステージに限定。固定上流の対象アンカー1件を照合、両構成のfixtureを更新。NTB互換修正は維持する。実機での原因確定・再生成・全回帰は未実施。

## 2026-12-06 Basic NCM評価開始条件

SS44 NCM評価版のARM生成・予約領域検査は完了（run 47629521384）。[SS44 README](../keyboards/ss44/README.md) に生成・接続・承認手順を記載。評価用機材でNCM列挙/DHCP、初期Restricted、物理入場、FIDOと設定操作の排他、RAM適用の読戻し、別承認付きFlash保存、電源再投入復元、切断/期限切れ/配送喪失、実行時RAM余裕を検証する。実行未確認。Secureの前提未成立のため実機のみ残る状態ではない。
