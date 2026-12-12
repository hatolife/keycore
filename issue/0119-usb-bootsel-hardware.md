# 0119 USB経由のBOOTSEL切替の実機確認

状態: 作業中
進捗: RP2350-Zeroの初回書込み・GetInfo後のボタンなしBOOTSEL切替は成功。再書込みはデバイスの権限エラー。Pico 1と認証永続化は未試験。
親: [0113](0113-m4-hardware-acceptance.md)

## 完了条件

- [ ] Pico 1とRP2350-Zeroの対応UF2を試験用基板に書き込み、通常のUSB列挙を確認する。
- [ ] `picotool reboot -u -f` を単独接続・複数台接続で確認し、対象基板だけがBOOTSELに入ることを `lsusb` で確認する。
- [ ] UF2を書き込まず通常起動へ戻し、テスト用認証情報の保持と物理承認を再確認する。
- [ ] 認証要求に対する物理承認の代わりに切替コマンドを送っても、認証が成立しないことを確認する。

実装とホスト試験は [0118](0118-usb-bootsel.md) を参照する。

## 2026-12-12 RP2350-Zero 実機結果

- Debianの直結ポート `1-8` だけを対象とした。予備のPico 2はハブ側 `1-2.1` に接続し、試験中はBOOTSELのまま維持した。Debian版picotool 2.1.1を使用した。
- SHA-256が `05513a2b459d639965b731d436343b0d441f9bb8948785e251f05bda9da887ea` の最小認証UF2を使用した。既存の `RP2350_Zero_Test` は `picotool save -p -v` で読み戻し照合付きで退避した。
- 1回目の `picotool load -v` は成功。通常起動後に `2e8a:10fe` のFIDO HIDとUSBリセットインターフェースを確認した。
- 最初の `picotool reboot -u -f` はUSB制御要求が `EPIPE` で拒否され、端末側の終了コードは0だった。`fido2-token -I` で対象基板のGetInfoを取得した後、同じ要求が成功し、直結ポートで `2e8a:000f` として再列挙した。
- 2回目の `picotool load -v` はpartition 0を選択した後、RP2350から `permission failure` が返って失敗した。その後の `picotool verify` は同じUF2と一致した。書込み試行は計2回で終了し、直結基板はBOOTSELのままとした。権限エラーの原因と再書込みの成立は未確認。
- Pico 1、単独接続、資格情報の保持、物理承認の負試験は未実施。
