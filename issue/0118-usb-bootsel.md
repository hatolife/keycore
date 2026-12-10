# 0118 USB経由のBOOTSEL切替

状態: 作業中
進捗: Pico SDK互換のUSBリセットと明示生成を実装し、ホスト確認済み。ARM生成と実機確認が残る。

## 完了条件

- [x] KeyCoreの明示構成で、picotool互換のUSBリセットインターフェースを提供する。
- [x] FIDO物理承認、設定許可、既定構成から分離する。
- [x] ホストで正規要求、異常要求、USBリセットによる保留解除、認証・フラッシュ処理中の拒否を確認する。
- [ ] Pico 1のminimal/integratedとWaveshare RP2350-ZeroのminimalのUF2を生成する。

## 作業内容と試験

- 独立したUSBクラスインターフェースで `picotool reboot -u -f` を受け付ける。認証とフラッシュが待機中で、USBステータス段階が完了した場合だけ、上流のRAM消去付きBOOTSEL再起動を呼ぶ。
- 固定Pico Fidoにminimal/integrated/既定minimalのステージングを適用し、既定minimalのUSBディスクリプタが不変であることを確認した。
- Cホスト試験はGCCとClangで確認。UF2検査はRP2040に加え、RP2350のARM Secure familyおよびE10対策の先頭ブロックを検証した。
- 既定は無効。開発構成のUF2の書込み・USB列挙・認証動作の結果は [0119](0119-usb-bootsel-hardware.md) に記録する。実機は未実施。
