# 0005 Pico 1 実機認証試験

親: [0064 実機検証](0064-hardware-validation.md)
状態: 完了
進捗: 残作業を0105（M3残作業）へ移管し管理上完了。未実施・未合格の受入条件は移管先で継続。
対象: A06
依存: 0003

## 完了条件

- [x] 試作用 Pico 1 に UF2 を書き込み、USB 認識を確認する。
- [ ] FIDO2/U2F、PIN 設定・変更・誤入力、物理承認の有無を確認する。
- [ ] 認証情報の登録・使用・削除、電源再投入後の永続性を確認する。
- [ ] 標準版と最小構成の違いを確認する。
- [ ] ファームウェア更新後の認証情報保持を検証する。

実アカウントの重要な鍵は登録しない。試験用認証情報を使用する。リセット等はデータ消失を明示した上で実施する。

## 最初に使う構成

Raspberry Pi Pico 1（RP2040）の認証単体試験には `keycore-pico-minimal.uf2` を使う。
初回の実機試験はこの構成から始め、複合USBは [0066](0066-composite-hardware.md)、
SS44は対象ボードと左右の役割を確認してから各子チケットで検証する。

1. [準備チケット](0086-pico-hardware-readiness.md) に記載した生成物を展開し、
   `sha256sum -c SHA256SUMS` で照合する。`keycore-commit.txt` と
   `source-revisions-minimal.txt` も試験記録に残す。
2. 書き換えてよい試験専用 Pico 1 を電源から外す。BOOTSELを押しながらUSB接続し、
   `RPI-RP2` ドライブに `keycore-pico-minimal.uf2` をコピーする。
   コピー後は自動で再起動する。既存用途の基板で書き換える場合は事前に確認する。
3. Linuxでは `lsusb` でUSB列挙、`fido2-token -L` で認証器を確認し、
   `fido2-token -I /dev/hidrawN`（実際のパスに置換）で認証器の情報を取得する。
   他の認証器は試験対象と取り違えないよう外しておく。
4. 試験用の認証要求を出し、BOOTSELに触れない場合は成功しないことを確認する。
   次の要求を出してからBOOTSELを新たに押して離し、登録と認証が成功することを確認する。
   要求前から押し続ける操作でも、押し直す前に成功しないことを確認する。
5. 上の完了条件に沿って、FIDO2とU2F、PIN、再接続後の永続性を個別に記録する。
   OS、試験ツールの版、UF2のSHA-256、操作、期待結果、実測結果を残す。
   PIN・資格情報・秘密鍵の値は記録しない。

## 実機試験（2026-12-06、Windows）

- 試験用Pico 1にbaseline/minimal/integratedを書込み。UF2の個別SHA-256、OSビルド番号は未採取。
- baseline: VID 2E8A/PID 10FE、HID-compliant fido、Keyboard、CCID、WebCCIDが正常列挙。Windows HelloのセキュリティキーPIN追加画面に到達。PIN登録・認証は未試験。
- minimal: USB入力デバイス、HidUsb、Code 10、ProblemStatus 0xC000000E（STATUS_NO_SUCH_DEVICE）。Windows Helloは挿入待ち。FIDO認識失敗。
- integrated: USB Composite DeviceがError。詳細ProblemCodeは未採取。[0066](0066-composite-hardware.md) 参照。
- 固定上流のUSB 2.10宣言とWCID無効時のBOS非提供の不整合を修正候補とする。ステージング処理でWCID無効時はUSB 2.00を宣言。原因確定には修正後の実機比較が必要。

### USB修正後の再試験（2026-12-06）

- `cf4a042a823fcf28bf00788209d1b5ea2f3ffe97` のBOS非提供時USB 2.00宣言修正後の試験として、利用者からWindows PnPの `HID-compliant fido` および `USB 入力デバイス` がともに `OK`（VID 2E8A/PID 10FE、非複合HID構成）との報告を受領。minimalのUSB列挙・HID開始を合格とする。実際のビルドコミット・UF2 SHA-256は未採取。
- 修正前のCode 10が解消したことからBOS不整合を有力な原因と判断する。USBパケットによる原因の直接確認は未実施。
- CTAP通信、PIN、FIDO2/U2F登録・認証、物理承認、永続性および修正版integratedの実機試験は未確認。

### Windows Hello PIN管理試験（2026-12-06）

修正後minimalについて、利用者から次の5項目がすべて成功したとの報告を受領。

- [x] Windows Helloのセキュリティキー管理で認識。
- [x] タッチ要求時のBOOTSEL押下・解放で進行。
- [x] PIN追加。
- [x] USB再接続後のPIN保持。
- [x] PIN変更。

CTAPのPIN管理通信は合格とする。物理承認の省略・事前押下の拒否、誤PIN、FIDO2/U2Fの資格情報登録・認証・削除・永続化、ファームウェア更新時の保持は未確認。PIN値は記録しない。実際のビルドコミットおよびUF2 SHA-256は未採取。

### WebAuthn登録試験（2026-12-06）

- 利用者から [Yubico WebAuthn Technical Demo](https://demo.yubico.com/webauthn-technical/registration) の `Registration completed!` 画面を受領。修正後minimalを選択した前提でWebAuthn登録成功と記録する。`Device not verified / Unknown device` と表示され、アテステーションの信頼性は未検証。
- 認証（GetAssertion）、discoverable credentialの有無、電源再投入後の資格情報保持、異常系は未確認。WebAuthn.ioとWebAuthn.meでは試験が進まなかったが、原因は未特定。

### WebAuthn認証試験（2026-12-06）

- 利用者からYubico WebAuthn Technical Demoの `Authentication successful!` 画面を受領。修正後minimalを選択した前提で登録済み資格情報による認証成功を記録する。
- 通常認証の成功画面以外のチェックリスト回答は確認できていない。USB再接続後認証、BOOTSEL未押下・事前押下保持の拒否、誤PINの拒否は未確認とする。
- U2F専用経路、discoverable credentialの有無、個別資格情報削除、更新時の資格情報保持、アテステーションの信頼性、実際のビルドコミット・UF2 SHA-256は未確認。修正版integratedの検証は0066で継続する。

### minimalからintegratedへの更新試験（2026-12-06）

- integratedのYubico WebAuthnデモ登録・認証成功画面および複合USBの正常列挙ログを受領。minimalで登録した既存資格情報やPINの更新時保持を示す個別報告は確認できていないため、更新保持は未確認とする。[0066](0066-composite-hardware.md) 参照。

2026-12-06 記録訂正: 以前の記録は成功画面から未回答のチェック項目まで合格と誤って判定していた。利用者が実際に明示した結果に限定し、未確認項目を戻した。

## 2026-12-08 残作業の移管による完了（利用者指示）

本チケットの残作業・全未達条件・未実施試験の担当を[0105](0105-pico-auth-acceptance.md)（M4）へ移管した。これにより旧票は管理上完了とする。上記の未完了チェック・状態記録は移管時点の履歴として保持し、合格に変更しない。新規試験・製品有効化を行ったものではない。以後の実績・不具合・受入結果は移管先へ記録する。

2026-12-08 所属再整理: 移管先はM4からM3残作業の管理親[0112](0112-m3-remaining.md)配下に変更した。旧票の完了状態、試験履歴、移管した条件は維持する。
