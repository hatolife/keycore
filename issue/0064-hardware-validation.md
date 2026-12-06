# 0064 実機検証

状態: 作業中
進捗: Pico 1実機でFIDO登録・認証/PIN、キーボード基本入力、WebHID設定読取り、NCM Basic読取り・物理診断版状態遷移8項目・非診断版複合動作8項目合格。各子の残条件・SS44等は継続検証。

実装・ホスト試験・ARM生成と実機合否を分離する。実機のみ残る元チケットは完了とし、実機合否は本親配下で管理する。実装不足・ホスト試験不足・ARM生成失敗・仕様未決定は元チケットに残す。

## 子チケット

- [ ] [0005](0005-pico-hardware-test.md) Pico 1実機認証試験
- [ ] [0065](0065-keyboard-hardware.md) キーボード入力・操作感の実機検証
- [ ] [0066](0066-composite-hardware.md) 複合USB・認証物理承認の実機検証
- [ ] [0067](0067-flash-hardware.md) 設定Flash永続化・電源断の実機検証
- [ ] [0068](0068-split-hardware.md) 左右分割通信・PIO電気特性の実機検証
- [ ] [0069](0069-configuration-hardware.md) 設定HID・SS44物理設定許可の実機検証
- [ ] [0070](0070-oath-hardware.md) TOTP/HOTPの実機検証
- [ ] [0071](0071-entropy-hardware.md) 乱数源・補助エントロピーの実機評価
- [ ] [0072](0072-manager-hardware.md) Managerと実認証器の連携検証
- [ ] [0073](0073-runtime-memory-hardware.md) 初期構成の実行時RAM・安定性評価
- [ ] [0074](0074-secret-memory-hardware.md) 秘密情報寿命・消去の実機評価

## 完了条件

- [ ] 対象となる全子の実機試験結果を記録する。未採用機能は対象外の理由を記録する。
- [ ] 未実施・不合格・検証不能を成功扱いしない。前提実装・生成を確認し、重大な不具合は修正・再試験する。

重要な実アカウントや秘密は使用しない。破壊的操作・不可逆な設定は事前確認する。通常開発を本親の完了待ちにしない。

## 実機環境確認（2026-12-03）

今回のローカル試験環境にはhidraw/ttyACMデバイスおよびUSBバス情報がなく、Pico・SS44実機へアクセスできない。書込み・接続・認証登録・物理承認を実施していない。子チケットは未着手のまま維持する。試験開始時は専用のテスト機・テスト認証情報を用意し、各子の前提実装と対象UF2を確認する。SS44書込み・製品Tap Dance・Managerの未実装部分を実機合格に含めない。

## Pico 1 初回実機試験の準備

[0086](0086-pico-hardware-readiness.md) で初回検証用UF2とローカル試験結果を管理する。
この作業環境ではPicoのUSB CDC列挙（`2e8a:000a`、`ttyACM0`）を確認した。
書込み後のFIDO HID列挙と認証動作は [0005](0005-pico-hardware-test.md) で記録する。

## 2026-12-06 Pico 1実機検証の進展

Windows接続のPico 1について、[0005](0005-pico-hardware-test.md) の認証基本動作、[0065](0065-keyboard-hardware.md) の3キー入力・Mod Tap・Layer Tap、[0066](0066-composite-hardware.md) の複合USB列挙、[0069](0069-configuration-hardware.md) のWebHID読取り、[0072](0072-manager-hardware.md) のNCM/HTTP/KCKM読取りと物理診断版の起動・停止・再入場・短押し拒否・切断/期限失効を利用者報告で確認した。各子の完了条件は維持し、親を作業中へ更新する。

### Pico NCM非診断版の複合動作（2026-12-06）

[0072](0072-manager-hardware.md) の非診断版8項目合格を利用者報告に基づき記録。初期Restricted、物理起動・停止、キーマップ読取り、Manager有効中と停止後のKeyboard/FIDO2動作、8080接続不可を確認。実機試験全体の完了条件は維持する。
