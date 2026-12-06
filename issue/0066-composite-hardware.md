# 0066 複合USB・認証物理承認の実機検証

親: [0064 実機検証](0064-hardware-validation.md)
状態: 作業中
進捗: Pico 1 integratedの複合USB・FIDO/Keyboard/設定HID列挙、WebAuthn、基本入力7項目、WebHID読取りに成功。NCM非診断版でManager有効中と停止後のKeyboard/FIDO2動作も成功。認証待ち中の入力・厳密な並行動作と負試験は未確認。

関連: [0004](0004-auth-host-test.md)、[0007](0007-composite.md)、[0018](0018-ctap-e2e.md)、[0063](0063-presence-choice.md)

## 前提

製品パッチ版CTAP試験と物理承認方式の決定後。0005の単体認証も参照。

## 完了条件

- [ ] FIDO/Keyboard/設定HIDの認識と認証待ち中の通常入力を確認。
- [ ] 要求後の新規ローカル物理操作のみで承認し、押しっぱなし・マクロ・設定・遠隔入力を拒否することを確認。
- [ ] 誤PIN・取消・タイムアウト・再接続時の独立性を確認。
- [ ] SS44明示ローカル承認版で左側実キーのみの承認、既存押下中の拒否、捕捉済み解放、設定承認失効・認証との排他、BOOTSEL通常版維持、異常時に別承認方式へ移行しないことを確認。
- [ ] 試験対象コミット・UF2 SHA256・基板版・手順・期待値・実測・合否を記録する。

Pico 1の複合USB列挙・通常時入力・認証試験を実施済み。失敗時は原因を記録し、実装チケットの再開または修正起票を行う。実アカウント・秘密を使用しない。

## 0063追加検証

- [ ] 利用可能な各物理承認方式、通知、承認キーの通常入力許可/抑止、取消時のキー解放、設定変更許可との排他を実機確認する。
- [ ] 実験構成の識別、通常構成との分離、PIN/UVの独立性、通常構成への意図しない混入がないことを確認する。非準拠実験構成は適合性試験の合格対象と混同しない。

- [ ] SS44明示ローカル版のForward/Suppress/SuppressOnSuccess各方式、長押し/2キー同時押し、短押し・他入力・取消・切断・走査途絶時の復帰、Mod Tap/Tap Danceの整合とHID解放、物理承認通知とUSB/FIDO優先表示を確認する。物理承認成立表示を認証全体成功と誤認しないことを確認する。

## 2026-12-06 Pico 1初回実機確認

Windowsで integrated を書込み、VID 2E8A/PID 10FE のUSB Composite DeviceがErrorとなった。子HIDの正常列挙・物理承認は未確認。ProblemCode、UF2 SHA-256は未採取。baseline/minimalとの比較および修正候補は [0005](0005-pico-hardware-test.md) 参照。

## 2026-12-06 USB修正後の再試験

- Windows PnP出力でUSB Composite Device、MI_00 HID-compliant fido、MI_01 HIDキーボード、MI_02 HID準拠ベンダー定義デバイスがすべてOK（VID 2E8A/PID 10FE）。子インターフェースの列挙を合格とする。
- 利用者からYubico WebAuthnデモの登録・認証成功画面を受領。minimalからのPIN・既存資格情報の保持は個別確認がなく未確認（以前の記録を訂正）。
- GPIO2/3/4による実キー入力、設定HIDのFeature Report通信、認証待ち中の入力、負試験、ビルドコミットとUF2 SHA-256は未確認。

## 2026-12-06 Pico 1キーボード入力試験

利用者報告でGP2/3/4の通常入力、Mod Tap、Layer Tap、レイヤー復帰、全解放の7項目が合格。[0065](0065-keyboard-hardware.md) に詳細を記録。認証待ち中の通常入力・GPIOによる承認の拒否・設定HID通信は未確認のため完了条件は維持する。

## 2026-12-06 Pico 1設定HID実通信試験

利用者報告およびOnline Configuratorの画面でBoard ID・Layer 0の既定3キー読取り成功を確認。[0069](0069-configuration-hardware.md) に詳細記録。認証待ち中の通常入力、GPIO操作による承認の拒否、各通信の同時動作は未確認のため完了条件は維持する。

## 2026-12-06 Pico NCM非診断版の複合動作

利用者報告でManager利用中および物理停止後のKeyboard入力・FIDO2認証が成功。[0072](0072-manager-hardware.md) に8項目の詳細を記録。認証待ち中の通常入力、要求の厳密な重複、GPIOによる誤承認の拒否、認証取消・誤PIN等の独立性は未確認。NCM構成の結果を設定HID構成の試験へ流用せず、完了条件は維持する。
