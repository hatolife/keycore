# 0119 USB経由のBOOTSEL切替の実機確認

状態: 作業中
進捗: RP2350-Zeroのボタンなし再書込みは成功。Pico 2専用UF2は生成・照合済みでUSBアクセス権の設定待ち。Pico 1と認証永続化は未試験。
親: [0113](0113-m4-hardware-acceptance.md)

## 完了条件

- [x] RP2350-ZeroでボタンなしでBOOTSELへ切り替え、UF2ドライブから再書込みして起動・照合できることを確認する。
- [ ] Pico 1の対応UF2を試験用基板に書き込み、通常のUSB列挙を確認する。
- [ ] Pico 2専用UF2で、ハブ側 `1-2.1` の初回起動、ボタンなしのBOOTSEL切替、UF2ドライブからの再書込みと照合を確認する。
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

## 再書込み失敗の調査

- `picotool info -a` のUSBコマンドのヘッダーを採取した。`guess_flash_size()` の512バイト読取りは `0x10800000`、`0x10400000`、`0x10200000` を通過し、`0x10100000` でUSBストールした。出力も `flash size: not determined due to access permissions` だった。フラッシュの内容は採取ログに含めていない。
- 実機のパーティション表で `0x10100000` は `PicoKeys Binding` の先頭で、BOOTSELからは書込みのみを許す `NSBOOT(w)` だった。ファームウェアのpartition 0は `NSBOOT(rw)` で、UF2の実データ `0x10000000`〜`0x100656ff` はその範囲に収まった。実機はSecure Boot無効だった。
- [picotool 2.1.1の容量推定](https://github.com/raspberrypi/picotool/blob/de8ae5ac334e1126993f72a5c67949712fd1e1a4/main.cpp#L2620-L2640) は [loadの消去・書込みより前](https://github.com/raspberrypi/picotool/blob/de8ae5ac334e1126993f72a5c67949712fd1e1a4/main.cpp#L4568-L4622) に呼ばれる。`info -a` はこの拒否を捕捉して容量不明と表示する。再書込み時のログと照合し、保護領域を読もうとする容量推定を失敗箇所と判断した。2.3.1のソースでもloadは同じ容量推定を呼ぶ。
- 起動直後の切替拒否は別件。固定上流では初期化時のフラッシュ処理が保留され得る。FIDOコマンドで起動したコア1がフラッシュ処理の準備を行うため、GetInfo後に解除された観測と整合する。拒否時の内部状態は実機未計測。
- BOOTSELのUF2ドライブを使う経路は [Raspberry Pi公式の書込み手順](https://www.raspberrypi.com/documentation/microcontrollers/c_sdk.html) にある。実機では直結側とハブ側のドライブを区別して認識できた。次回試験の候補とし、今回は追加書込み・OTP変更・保護設定変更を実施していない。

## 2026-12-12 UF2ドライブ経由の再書込み

- USBコマンドでBOOTSELに入っていた直結ポート `1-8` を、sysfsとマウント先のデバイス番号で照合した。対象は `/dev/sda1` の `/media/user/RP2350`。ハブ側のPico 2の `/media/user/RP23501` は試験対象外とした。
- SHA-256照合済みの同じUF2（831,488バイト）を `KEYCORE.UF2` として1回コピーした。全バイトの転送と同期が成功し、RP2350-Zeroは自動再起動して `2e8a:10fe` のKeyCoreとして認識された。
- FIDO GetInfoに応答し、`picotool reboot -u -f` でボタン操作なしにBOOTSELへ戻った。`picotool verify` で読み戻しがUF2と一致し、パーティション表のBOOTSEL権限も試験前と同じだった。その後、通常起動とFIDO GetInfoの応答を再確認した。
- 直結側は通常起動、ハブ側は元のBOOTSEL状態で試験を終了した。今回は同一UF2であり、版をまたぐ更新と資格情報保持は未試験。

## Pico 2の追加試験

- Pico 2専用の最小認証UF2を準備する。USB権限はハブ側 `1-2.1` に限定し、初回書込み前に既存ファームウェアを退避する。
- [生成run 48950744546](https://github.com/hatolife/keycore/actions/runs/48950744546) でPico 2専用UF2を生成した。[成果物](https://github.com/hatolife/keycore/actions/runs/48950744546/artifacts/16606751945) のZIPとUF2のSHA-256は照合済み。UF2は `build/usb-bootsel-pico2-0119/keycore-pico2-minimal-usb-bootsel.uf2`、SHA-256は `734c50e9a7df2e43c88d8903d774bb76f7978a32092bfdb1ce2a2b010e5b0a7a`。
- `picotool info` の基板指定は `pico2`。ARM Secure UF2のペイロードは415,232バイトで、認証データから分離した予算1,048,576バイト内。ローカルでUF2予算・形式試験とUSB制御要求のホスト試験に成功した。
- ハブ側Pico 2は `2e8a:000f` で列挙した。Debian上のUSBノードが `root:root` のため、picotoolでの読取りと通常起動後のUSB制御は権限設定待ち。Pico 2への書込みは0回。
